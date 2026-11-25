# Validation

Principle: **an implementation is never validated only against code that shares its algorithm.**
Every numerical claim in MXplore is checked by at least one oracle that is independent in
algorithm, and wherever possible also in implementation and language.

## Oracles

| Oracle | Independence | Used for |
|---|---|---|
| Spec-level brute force (`test_round_exhaustive`) | Decodes codes from the spec formulas with `ldexp`, builds the sorted value lattice of each format, and picks neighbours by exact comparison. Uses no bit manipulation and none of the library's rounding logic. | all small formats × all rounding/overflow/flush modes |
| Host FPU (`test_host_fp`) | x86 SSE conversions under `fesetround`, plus host exception flags | binary32 in 4 modes, including INEXACT/OVERFLOW flag agreement |
| Compiler/libgcc `_Float16` (`test_host_fp`, GCC ≥ 12) | soft-float runtime | exhaustive binary16 decode and conversions |
| bfloat16 bit trick (`test_host_fp`) | classic `(b + 0x7FFF + lsb) >> 16` | bfloat16 nearest-even |
| Exact double sums and host `fmaf` (`test_dot`) | IEEE hardware | single-block dot products (exact in binary64, then one host rounding); tier 2 with `group = 1` against a chain of `fmaf` calls |
| Host binary32 adder model (`test_dot`) | host additions and conversions under `fesetround`; flush, saturation, DAZ and +0 are applied by explicit rules, not by MXplore code | tier 2 with `round_groups`: 32,000 dots of integer blocks with NaN-free E8M0 scales over the full exponent range, rounded into binary32 with saturation, then accumulated in binary32 under every combination of overflow policy, flush, DAZ and zero-sign policy, in 4 rounding modes |
| MPFR 3.1 at 4096 bits (`test_mpfr`, optional) | arbitrary-precision library | wide-range multi-block dots over the full E8M0 scale range, cancellation, 4 rounding modes to binary32/64/16 and bfloat16 (with subnormals), tier-2 groups 1/3/8/32/33 |
| ml_dtypes 0.7.0 (`tests/data/conv_ml_dtypes.txt`) | independent C++ implementation (Google) | 20,888 scalar conversions into 8 element/scale formats |
| gfloat (`tests/data/block_gfloat.txt`) | independent Python implementation (Graphcore) | 360 MX blocks quantized with the OCP floor rule |
| Python `fractions` (`tests/data/dot_fraction.txt`) | exact rationals; element values decoded by gfloat; the binary32 rounding is self-checked against NumPy on 200,000 doubles before any vector is written | 400 multi-block dots |
| OCP / OFP8 spec tables (`test_format`, `test_block`) | hand-transcribed known answers | format tables, conversion rules, scale rules |
| RTL simulation of cvfpu MXDOTP (`models/mxdotp/rtl`, `tests/data/mxdotp_rtl.txt`) | the hardware itself (`pulp` `35cb37e`) in Questa 2023.4; MXplore only generates the inputs and checks the outputs | `models/mxdotp`: 10,000,000 operations over all source formats, both accumulators and six rounding modes, 0 mismatches in results and flags; 4,000 vectors kept for regression ([details](../models/mxdotp/VALIDATION.md)) |
| RTL simulation of MANTA (`tests/data/manta_rtl.txt`) | the hardware itself (`0e804cb`) on its designer's HWPE testbench in Questa 2023.4; the testbench is internal | `models/manta`: 41,472 BF16 outputs, 672 MXINT8 matmul blocks and 240 quantize-only blocks, 0 mismatches; 149 outputs and the 240 blocks kept for regression ([details](../models/manta/VALIDATION.md)) |
| RTL simulation of MXCore (`models/mxcore/rtl`, `tests/data/mxcore_rtl.txt`) | the hardware itself (`gwaihir` `955ba9d`, with cvfpu `e49def0`) in Questa 2023.4; MXplore only generates the inputs and checks the outputs | `models/mxcore`: 10,000,000 dot-product operations and 1,000,000 output blocks, 0 mismatches; 2,000 operations and 300 blocks kept for regression ([details](../models/mxcore/VALIDATION.md)) |
| MXCore PyGolden (`tests/data/dot_mxcore_pygolden.txt`) | the MXCore team's bit-level Python model (fixed-point window anchored at 2^-34, self-checked against mpmath), pulp-platform/MXCore `gwaihir` `e8cf4ba`; different algorithm and implementation | 617 GEMM dot products: E5M2/E4M3/E3M2/E2M3/E2M1/INT8 × binary32/bfloat16 accumulators × hardware vector sizes 8/16/32, reproduced by tier 2 (see [below](#mxcore-golden-model)) |

## Results (2026-11-24)

| Test | Checks | Result |
|---|---|---|
| `test_round_exhaustive` | 94,104,420 over 792 float and 108 integer formats, both zero-sign policies | pass |
| `test_host_fp` | 28,016,639 (GCC 14, including binary16) | pass |
| `test_mpfr` | 368,400 | pass |
| `test_dot` | 143,359 | pass |
| `test_golden` | 44,995 | pass |
| `test_mxdotp` | 12,012 (4,000 RTL vectors) | pass |
| `test_manta` | 7,068,473 (149 RTL outputs, 240 RTL blocks, 200,000 random blocks against the OCP quantizer) | pass |
| `test_mxcore` | 28,978 (2,000 RTL operations, 300 RTL blocks, 51 PyGolden dot products) | pass |
| `test_block`, `test_format` | about 3,500 | pass |
| `examples/*` | run as tests | pass |

Toolchains: GCC 8.5, GCC 14.2 and Clang 17 on x86-64 Linux, warning-free with
`-Wall -Wextra -Wpedantic -Wshadow`. The whole suite also passes under
`-fsanitize=address,undefined -fno-sanitize-recover=all`.

Known divergences from the external oracles are excluded from the golden files and documented in
[numerics.md](numerics.md#divergences-from-other-libraries).

## Running

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Regenerating the golden vectors requires Python with `numpy`, `ml_dtypes` and `gfloat`; isolate
them in a virtual environment:

```sh
python -m venv .venv && .venv/bin/pip install numpy ml_dtypes gfloat
.venv/bin/python tools/gen_golden.py tests/data
```

The MXCore vectors need a checkout of pulp-platform/MXCore and a virtual environment with
`numpy` and `mpmath`. The script imports only the `PyGolden` package from the checkout:

```sh
.venv/bin/python -I tools/gen_mxcore_vectors.py <MXCore checkout> tests/data/dot_mxcore_pygolden.txt \
    --source "gwaihir e8cf4ba"
```

The MXDOTP RTL check needs Questa, CMake, a C++ compiler and network access to clone cvfpu; see
[models/mxdotp/VALIDATION.md](../models/mxdotp/VALIDATION.md):

```sh
models/mxdotp/rtl/run.sh 1 1000000
```

The MXCore RTL checks also clone MXCore and hwpe-stream; see
[models/mxcore/VALIDATION.md](../models/mxcore/VALIDATION.md):

```sh
models/mxcore/rtl/run.sh 1 1000000
models/mxcore/rtl/run_quant.sh 1 200000
```

## MXCore golden model

On 2026-11-17, PyGolden's `mxcore_gemm` was run once on 60,707 dot products
(`--cases 800 --seed 7`). Every result was compared with `mxp_dot_datapath` using the same check
as `test_golden`. Coverage was measured with a separate exact-rational re-simulation, which is not
shipped. The 617 vectors in `tests/data` are the reproducible regression subset.

- **Configuration.** E8M0 scales, round-to-nearest-even, overflow to ±Inf, and
  `group` = the hardware vector size VS (8, 16 or 32), so one rounding per VS products. For FP4,
  `group` = 2·VS and the scale block holds 64 elements, as in MXCore. INT8 elements have weight 1
  (`mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0)`).
- **Result.**
  - 60,131 results are bit-exact, including ±Inf and NaN.
  - The other 576 differ only in the sign of a zero result.
  - No other mismatches.
  - PyGolden's internal mpmath check passed on every step.
  - A third model in exact rational arithmetic agrees with both in value on all 57,342 vectors
    without special inputs.
- **Coverage** (rounding steps):
  - 7,800 exact ties and 393 carries into the next binade;
  - 8,175 subnormal results, 8,111 underflows to zero and 3,159 overflows to Inf;
  - 4,608 cancellations of at least 8 bits and 1,980 exact cancellations;
  - 3,365 vectors with NaN/Inf elements, NaN scales or special accumulators.
- **The zero-sign divergence.** If the accumulator is far above a block, PyGolden returns it
  unchanged: the alignment shift exceeds 67 + log2 VS, which for a zero accumulator means a combined
  block scale (product of both operands' scales) below about 2^-185. For a nonzero accumulator this equals round-to-nearest-even. A zero
  accumulator, however, keeps its sign, while tier 2 rounds the tiny sum and takes its sign (IEEE
  754).
  - This rule predicts all 5,156 zero results of the run exactly.
  - MXplore raises `UNDERFLOW` in every divergent case. `test_golden` accepts only that case.

This shows that tier 2 reproduces the MXCore *golden model*. It is not evidence about the RTL.
The RTL-validated [models/mxcore](../models/mxcore/VALIDATION.md) also reproduces the 51 of these
vectors that use MXCore's hardware configuration (VS 32, FP32 accumulator).

## Differential testing against RTL (Phase 3)

Tier-3 models are accepted only with RTL-generated vectors. Proposed vector line format, one
operation per line, all fields hexadecimal:

```
<op> <fmt_a> <fmt_b> <acc_fmt> <rounding> <n> ; <a_scales> ; <a_elems> ; <b_scales> ; <b_elems> ; <acc_in> ; <acc_out> <flags>
```

Each model directory must contain a `VALIDATION.md` that records:

- the RTL repository and revision;
- the testbench and its configuration;
- the vector count, split into random and directed vectors (specials, subnormals, cancellation,
  saturation, bypass paths, every supported format and rounding mode);
- the supported scope: formats, modes and known unsupported features.

Mismatches are bugs in the model, in the vectors, or in the RTL. They are never tolerated with a
tolerance.

## Not yet validated

- **Hardware beyond the documented scopes.** Each tier-3 model matches RTL simulation only within
  the scope of its `VALIDATION.md`. For example, no accelerator-level MXCore testbench was run.
- **Big-endian hosts and MSVC builds.** Untested; the code does not depend on byte order, because
  packing is defined bitwise.
