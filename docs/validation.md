# Validation

MXplore is never validated only against code that shares its algorithm. Every numerical claim is
checked by at least one oracle that is independent in algorithm, and wherever possible also in
implementation and language.

## Oracles

| Oracle | Checks |
|---|---|
| Spec-level brute force (`test_round_exhaustive`) | every code of 792 float and 108 integer formats, decoded from the spec formulas; rounding picks neighbours by exact comparison, under every mode, overflow, flush and zero-sign policy |
| Host FPU and compiler (`test_host_fp`) | binary32 conversions in four rounding modes with host flags; exhaustive binary16 against `_Float16`; bfloat16 against the classic bit trick |
| Host arithmetic (`test_dot`) | single-block dots against exact double sums and `fmaf` chains; tier-2 group rounding against a host binary32 adder model |
| MPFR at 4096 bits (`test_mpfr`, optional) | wide-range multi-block dots in four rounding modes to binary32, binary64, binary16 and bfloat16 |
| ml_dtypes, gfloat, Python `fractions` (`test_golden`) | 20,888 scalar conversions, 360 quantized blocks and 400 multi-block dots |
| OCP and OFP8 specification tables (`test_format`, `test_block`) | format tables, conversion and scale rules |
| MXCore PyGolden (`test_golden`) | 617 dot products reproduced by tier 2, except for zero signs where PyGolden keeps the accumulator, as the hardware does |
| RTL simulation (`test_mxdotp`, `test_manta`, `test_mxcore`) | the hardware models against vectors from RTL simulation; see [Hardware Models](models.md) |

## Results (2026-11-24)

| Test | Checks |
|---|---|
| `test_round_exhaustive` | 94,104,420 |
| `test_host_fp` | 28,016,639 (GCC 14, including binary16) |
| `test_manta` | 7,068,473 |
| `test_mpfr` | 368,400 |
| `test_dot` | 143,359 |
| `test_golden` | 44,995 |
| `test_mxcore` | 28,978 |
| `test_mxdotp` | 12,012 |
| `test_block`, `test_format` | about 3,500 |

All tests pass with GCC 8.5, GCC 14.2 and Clang 17 on x86-64 Linux, without warnings under
`-Wall -Wextra -Wpedantic -Wshadow`, and under `-fsanitize=address,undefined`. The examples also
run as tests.

## Running

```sh
ctest --test-dir build --output-on-failure
```

The golden vectors in `tests/data/` can be regenerated with the pinned Python packages:

```sh
python -m venv .venv && .venv/bin/pip install -r tools/requirements.txt
.venv/bin/python tools/gen_golden.py tests/data
.venv/bin/python -I tools/gen_mxcore_vectors.py <MXCore checkout> tests/data/dot_mxcore_pygolden.txt --source "gwaihir e8cf4ba"
```

The RTL testbenches need Questa and network access to clone the RTL; see the pages of
[cvfpu MXDOTP](models/mxdotp.md#testbench) and [MXCore](models/mxcore.md#testbenches).

## Known differences from other libraries

| Case | MXplore | Others |
|---|---|---|
| E8M0 nearest-even tie | away from zero | ml_dtypes: same; gfloat: even code |
| Encoding 0 into E8M0 | 2^-127, `UNDERFLOW` | ml_dtypes: NaN |
| NaN into FP6 or FP4 | code 0, `INVALID` | ml_dtypes: the −0 code |
| MXINT8 −2.0 | never produced by `mxp_fmt_ocp_int8()`; use `mxp_format_int(8, -6, 1, MXP_INT_TWOS_COMPLEMENT, 0)` for the asymmetric variant | gfloat, pychop: produced |
| Inf in a block | NaN scale | gfloat, pychop: scale 2^127 with saturation |
| Default element rounding | nearest-even | microxcaling: ties away from zero |
