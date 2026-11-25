# MXplore design and Phase 1 assessment

This document records the Phase 1 research (existing implementations, emulation strategy),
the architecture implemented in v0.1, and the roadmap with validation milestones.

Claims about external projects are tagged **[V]** (verified in the source code or specification
text at the stated revision) or **[U]** (taken from a README, paper or web page; not verified in
source). Revisions are those reviewed on 2026-11-17.

## 1. The core problem: the OCP specification does not define hardware results

The OCP MX specification defines encodings and value semantics, and recommends one conversion
algorithm. It explicitly leaves the dot-product arithmetic open:

> "The internal precision of the dot product and order of operations is implementation-defined."
> (OCP MX v1.0, §6.1) [V]

The general dot product "should be a scalar Float32 number" (§6.2) [V], but its rounding and
overflow are unspecified. In v1.1 (October 2026), §6.1 and §6.2 add "When the dot product is
outside the range of the output type, C is implementation-defined" [V]. Two OCP-compliant
accelerators can therefore return different bits for the same operands. Bit accuracy can only be
claimed against a specific datapath, never against "MX" in general. MXplore makes this explicit
with three tiers whose labels are never mixed:

| Tier | API | Semantics | What may be claimed |
|---|---|---|---|
| 1. Mathematical reference | `mxp_dot_exact` | exact sum of all products (and an optional addend), rounded once | correctly rounded result; **not** a hardware model |
| 2. Configurable arithmetic | `mxp_dot_datapath` + `mxp_datapath` | a parameterized datapath; v0.1 implements fused groups of `group` products added to an accumulator with one rounding per group | exactly the documented parameterized semantics |
| 3. Hardware model | `models/<accelerator>/` (MXDOTP, MANTA, MXCore) | a tier-2 configuration (or extension) plus a validation record against RTL vectors | bit-equivalence within the validated scope only |

## 2. Review of existing implementations

### 2.1 Scalar low-precision emulators

| | FlexFloat | FloatX | CPFloat |
|---|---|---|---|
| Revision | `675e97b` (2023-04) | `a67318f` (2020-01) | `7dabbe1` (2023-10) |
| Storage | backend float/double/quad + `{exp_bits, frac_bits}` | backend type; compile-time template or runtime `floatxr` | plain float/double arrays + per-call options |
| Exponent bias | fixed IEEE bias | fixed IEEE bias | `emin = 1 - emax` hard-wired |
| Special encodings | all-ones exponent = Inf/NaN | same | IEEE-like only |
| Rounding | round/sticky bits read from backend bits, then an FP add of one ulp; mode from host `fegetround()` | integer RNE only | integer add-and-mask; 9 modes, per call |
| Overflow | Inf in every mode, including RZ/RD (non-IEEE, asserted by its own tests) | Inf | IEEE |
| Operations | host op, then round; `ff_fma` with a directed-mode trick (untested) | host op, then RNE | host op, then round; fma via host `fma`, then round |
| OCP E4M3 / FP6 / FP4 / E8M0 / FNUZ / saturation | no / no / no / no / no / no | no | no |
| Licence | Apache-2.0 | Apache-2.0 | LGPL-2.1-or-later |

All rows [V]. Further observations [V]:

- FlexFloat's `ff_fma_any` can leave a directed rounding mode set in the caller's environment.
- FlexFloat relies on `#pragma STDC FENV_ACCESS ON` at `-O3`. GCC ignores this pragma [U].
- FloatX's non-double backends use hard-coded binary64 masks.
- CPFloat's arithmetic tests compare `cpf_op` against `cpfloat(host_op)`, so the library is checked against itself.
- CPFloat's MEX "E4M3" preset is precision 4 with emax 7, giving a maximum of 240, not OCP's 448.

None of the three can represent the OCP FP8 E4M3 top binade, the FP6/FP4/E8M0 formats, FNUZ
formats, or saturating conversion. All of them round a host-precision result after each
operation.

### 2.2 MX-oriented libraries

| | microxcaling | gfloat | pychop | MXsim | ml_dtypes |
|---|---|---|---|---|---|
| Revision | `7bc4195` (2024-08) | `ee3b1aa` (2026-11) | `a931d0a` (2026-11) | `14b3ada` (2026-11) | 0.7.0 |
| Language | PyTorch + C++/CUDA | Python | NumPy (+torch/JAX/TF wrappers) | MATLAB + CPFloat | C++ + NumPy dtypes |
| Bit encodings | no (fake-quantized floats) | yes | no | no | yes (scalars) |
| Scale computation | `floor(log2(amax))` in FP32 (Python) or exponent bits (CUDA) | `floor(log2(amax)) - emax` in array dtype, clamp ±127 | exact via `frexp` | `floor(log2)` in double, optional `expAdj` | n/a |
| Default element rounding | **ties away from zero** (`"nearest"`) | RNE | RNE | RNE (CPFloat) | RNE |
| Dot / accumulation | `torch.matmul` on fake-quantized FP32 (BF16 inputs in "medium" mode) | none | `F.linear` | each product and running sum rounded to the accumulator format | `np.dot` in float32 |
| Licence | MIT | MIT | MIT | BSD-2 (+LGPL CPFloat) | Apache-2.0 |

All rows [V]. The libraries disagree with each other on points that matter for bit accuracy [V]:

| Case | microxcaling | gfloat | pychop | MXsim | ml_dtypes | MXplore default |
|---|---|---|---|---|---|---|
| MXINT8 −2.0 (code 0x80) | never produced | produced | produced | n/a | n/a | never produced (decoded as −2) |
| Scale overflow | NaN | clamp | clamp | clamp | n/a | clamp (option: NaN) |
| Inf in block | NaN block | scale 2^127, saturate | scale 2^127, saturate | NaN block | n/a | NaN scale (MX v1.1) (option: element-wise) |
| All-zero block scale | 2^-127 | 2^-127 | 2^-127 | 1.0 | n/a | 2^-127 |
| E8M0 tie at 3.0 | n/a | 2.0 | n/a | n/a | 4.0 | 4.0 |
| Default element rounding | ties away | RNE | RNE | RNE | RNE | RNE |

Precision defects found [V]:

- **microxcaling:** in the Python path, FP32 `floor(log2(x))` returns `e` for the largest float below `2^e` (|e| ≥ 3). This was verified by arithmetic, not by running the library. FP32 `floor(|A|+0.5)` also rounds `0.5 - 2^-25` up.
- **gfloat:** `compute_scale_amax` uses `log2` in the array dtype, so it has the same misread for float32 arrays. With float64 arrays holding float32 values it is safe.
- **MXsim:** CPFloat options persist across calls, so the accumulator and output roundings inherit element settings unless they are set explicitly. MXsim's code also contradicts its own tests on NaN handling.

### 2.3 PULP hardware and golden models

- **MANTA (MXINT8)**
  - No public paper, RTL or golden model was found [V: absence in the 340 public pulp-platform repositories, GitHub code search, arXiv].
  - The only public trace is a TU Delft MSc thesis, "MXITA: Design and Implementation of Microscaling Integer Accelerator for Neural Networks" (Sept 2025), whose Table 6.2 caption mentions MANTA [V]. That MANTA is MXITA is an inference [U].
  - The thesis describes the datapath [V]:
    - INT8 MACs in a systolic array for the sum inside one block;
    - an INT→FP32 cast of each block result;
    - the scale applied "by adding its value to the FP exponent";
    - an FP32 adder across blocks.
  - It does **not** specify [V]: the accumulator width, the rounding of the cast and of the FP32 adder, scale overflow and NaN handling, or the OCP 2^-6 element scale.
  - Verification was tolerance-based (`|REF - DUT| < 0.0001%`), not bit-exact [V].
  - Its designer confirmed (private communication, 2026-11-17) that each block is summed in
    integer and then converted to FP32, unlike MXCore's Kulisch-style accumulator, and that
    microxcaling's FP32 emulation was the designer's reference [V].
  - Resolved from the RTL and with its designer, and validated against RTL simulation [V,
    [models/manta](../models/manta/VALIDATION.md)]:
    - INT8 elements have weight 1, and each block is summed in a 21-bit register;
    - the scales are added to the exponent, saturating at 2^128 and flushing below 2^-126;
    - the FP32 accumulator rounds to nearest-even with saturation, flush-to-zero,
      denormals-are-zero and +0;
    - the output is BF16 or MXINT8.
- **MXDOTP**
  - Sources: cvfpu `feature/mxdotp` `d9855a0` and `pulp` `35cb37e`; arXiv:2505.13159 [V].
  - Per instruction: 8 FP8 products plus an FP32 accumulator, summed in a 95-bit fixed-point window anchored at 2^-34. The accumulator keeps 24 extra bits and a sticky bit. There is one rounding call, and the scales (code − 127) are added.
  - Exact zeros return +0 on the regular path.
  - If the accumulator lies more than 70 bits above the window, the RTL returns it unchanged. That ignores the rounding direction, so only RNE is trustworthy.
  - The `pulp` branch adds FP6, FP4 and INT8 sources and a BF16 destination. INT8 products are placed at weight 1, without OCP's 2^-6 element scale.
  - Validated against RTL simulation of `pulp` `35cb37e` [V, [models/mxdotp](../models/mxdotp/VALIDATION.md)]. The model is tier 2 with `group` = the elements of one instruction, plus the RTL's shortcut, zero-sign and flag rules.
- **MXCore** (ISVLSI 2026) [V]:
  - It uses cvfpu's `fpnew_mxdotp_multi_opt`, with VectorSize 32: 32 FP8 or 64 FP4 products per
    instruction, an FP32 accumulator, and a 97-bit window whose shortcut bound is 72 instead of 70.
  - MXFP4 scale pairs cover 64 elements, not OCP's 32.
  - Its output quantizer emitted the scale as a two's-complement exponent byte at `edf45a6`. Since
    `b585dca` it emits E8M0.
  - It ships a Python golden model, PyGolden, whose README calls it a "bit-accurate reference".
    On branch `gwaihir` (`e8cf4ba`) it rounds once per VS products (2·VS for FP4) into FP32 or
    BF16 with round-to-nearest-even. INT8 elements have weight 1.
  - Tier 2 with `group` = VS reproduces 60,131 of 60,707 PyGolden dot products bit for bit. The
    other 576 differ only in the sign of a zero result, from PyGolden's alignment bypass [V,
    [validation.md](validation.md#mxcore-golden-model)].
  - Validated against RTL simulation of `gwaihir` `955ba9d`, for both the dot-product unit and
    the output stage [V, [models/mxcore](../models/mxcore/VALIDATION.md)]. The output stage
    differs from exact OCP conversion for subnormal elements and FP32 subnormal inputs, and the
    model reproduces both. The model also reproduces the 51 PyGolden vectors with VS 32 and an
    FP32 accumulator [V].
- **iDMA on-the-fly MX quantizer** [V]:
  - Scale: E8M0 floor rule with an optional RCEIL.
  - Elements: RNE with saturation; Inf/NaN poisons the block.
  - Its GVSoC model clamps the scale exponent to [−128, 127], which contradicts its own documentation.
- **GVSoC** [V]:
  - It vendors FlexFloat (the default ISS float library) and Berkeley SoftFloat.
  - `vfdotpex` (ExSdotp) is emulated as a chain of separately rounded operations, marked `TODO: PROPER DOTP`, and is therefore not bit-accurate.
  - There is no MXDOTP model.
- **cvfpu FP8ALT (E4M3)** is IEEE-style outside MX operations (maximum 240) and OCP-style inside them (maximum 448) [V]. MXplore expresses both (`MXP_SPECIALS_IEEE` vs `MXP_SPECIALS_FN`).

### 2.4 Parametric models of matrix-multiply hardware

- **Fasi, Higham, Mikaitis and Pranesh (2021)** [V], V100 FP16:
  - exact products;
  - alignment to the largest magnitude with no guard bits;
  - truncation;
  - normalization only at the end;
  - binary32 output rounded toward zero.
- **Khattak and Mikaitis, "Accurate Models of NVIDIA Tensor Cores"** (arXiv:2512.07004, ACM TACO) [V]:
  - The models were refined until bit-exact on about 10^7 vectors.
  - Parameters:
    - number of fused terms;
    - extra alignment bits;
    - alignment precision (integer and fraction bits);
    - alignment rounding;
    - accumulator width;
    - an e_min floor;
    - final rounding;
    - subnormal support and normalization points.
  - Public MATLAB code exists, and it depends on CPFloat.
  - There is no MX block-scaled model.
  - This parameterization is the template for MXplore's tier-2 extension in Phase 3.

### 2.5 Reuse decision

- **No numerical backend dependency.** FlexFloat, FloatX and CPFloat cannot represent the OCP
  element and scale formats. They all round host results, which exposes fused operations to double
  rounding, and FlexFloat depends on the global host floating-point environment. The integer core
  that replaces them is small (about 600 lines) and already reaches about 30 ns per
  multiply-accumulate without optimization.
- **Reused as independent test oracles:**
  - ml_dtypes conversions and gfloat block quantization, both as golden vectors;
  - MPFR, as an optional test dependency;
  - the host FPU and the compiler's `_Float16`.
- **Reused as specifications and targets:**
  - OCP MX v1.0/v1.1 and OFP8 r1.0/r1.1;
  - the MXDOTP and MXCore RTL;
  - the Khattak–Mikaitis parameterization.

## 3. Host-precision emulation: when is it sufficient?

FlexFloat's approach keeps each value in a wider host type and rounds it to the target after
every operation. It is correct when all of the following hold:

1. **The operation is a single IEEE operation.** For +, −, ×, ÷ and √, rounding twice to
   nearest-even is innocuous when the host precision is at least 2p + 2 [U, classical result].
   Binary64 therefore covers targets with p ≤ 25, which includes all MX element formats.
2. **The target is IEEE-like.** Its maximum exponent must encode Inf/NaN, its bias must be the
   IEEE bias, and it must use IEEE overflow. The OCP formats violate this: E4M3 uses its top
   binade, FP6/FP4 have no Inf/NaN, and E8M0 has no zero.
3. **The rounding direction is the host's** and is honoured by the compiler (FENV_ACCESS). This
   is fragile in practice.
4. **Exponents stay inside the host's normal range.**

It is **not** sufficient for MX hardware emulation, because:

- **Fused multi-term sums are not single operations.** E5M2 products already span 2^-32 to 2^32,
  E8M0 scales add ±254 bits of range, and a 32-term block sum is generally not representable in 53
  bits. Summing in double and then rounding is a double rounding with no innocuity guarantee.
- **Hardware datapaths are not IEEE.** They truncate shifted-out bits without a sticky bit,
  accumulate in non-IEEE widths, flush subnormals, round to odd internally, wrap integers,
  canonicalize NaNs and fix the sign of zero.
- **OCP formats are not IEEE-like.** See condition 2 above.

**MXplore strategy.**

- **Integer-only core.** Every value is decoded to an exact `(sign, significand, exponent)`.
  Products are exact integer multiplications, and sums go to an exact wide fixed-point
  accumulator.
- **One rounding primitive.** Every rounding is done once, by `round_finite`, from an exact value
  plus a sticky bit.
- **Host floating point only as an exact container.** It is used to decompose float/double inputs
  and to construct float/double outputs, both bit-exactly.
- **No host floating-point state.** The core never reads the floating-point environment, and the
  build stops with an error under `-ffast-math`. Results are therefore independent of the host
  rounding mode, FTZ/DAZ, x87 excess precision and FMA contraction.

A host-FP fast path remains a legitimate optimization where exactness can be proven. For example,
MXFP4, MXFP6 and MXINT8 single-block sums fit in 53 bits. Such paths must be proven exact and
differential-tested against the exact path (Phase 3).

## 4. Architecture

```
include/mxplore/            public C API (C99/C++)
  common.h                  status codes, exception flags, rounding policy (mxp_rounding)
  format.h                  format descriptors, exact decode/encode, conversions      [format layer]
  block.h                   block formats, packing, scale rules, quantize/dequantize  [block layer]
  dot.h                     tier-1 exact dot, tier-2 datapath dot                     [execution layer]
src/
  core.hpp                  derived format constants, exact Value, round_finite<Bits>()
  exact_sum.hpp             exact wide accumulator with special-value and signed-zero tracking
  format.cpp block.cpp dot.cpp
models/                     tier-3 hardware models and their validation records (empty in v0.1)
tests/ tools/ examples/ docs/
```

Design rules:

- **Format semantics are separate from arithmetic semantics.** `mxp_format` says only what each
  code means. How values are rounded, saturated, accumulated and ordered is carried by
  `mxp_rounding`, `mxp_quant_cfg` and `mxp_datapath`.
- **Operations act on encoded data.** Operands are `mxp_mx_operand` views, pointers into memory
  holding packed codes. The library never re-quantizes FP32 inputs implicitly; quantization is a
  separate, explicit call.
- **No simulation concerns.** No timing, memory model, registers or DMA. A simulator such as
  GVSoC keeps those and calls MXplore only for numerical results
  (`examples/accelerator_tile.cpp`).
- **Unsupported means rejected.** Configurations outside the documented limits return
  `MXP_ERR_UNSUPPORTED` and are never approximated. Undersized output buffers return
  `MXP_ERR_BUFFER`.
- **No global state.** All functions are re-entrant.

## 5. Principal data structures

| Type | Role |
|---|---|
| `mxp_format` | Element or scale encoding: `MXP_KIND_FLOAT` with exponent/mantissa bits, bias, sign, subnormal flag and special-value family (`IEEE`, `FN`, `FNUZ`, `NONE`); or `MXP_KIND_INT` (two's complement or sign-magnitude, implicit LSB exponent, symmetric range). See [formats.md](formats.md). |
| `mxp_unpacked` | Exact value interchange: class plus `(-1)^sign · sig · 2^exp`. |
| `mxp_rounding` | Rounding direction (RNE, RNA, RTZ, RUP, RDN, round-to-odd), overflow policy (saturate, IEEE-special, wrap), flush-to-zero, zero sign (IEEE or always +0). |
| `mxp_block_format` | Element format, scale format and block size; the value of element i is `decode(scale[i/k]) · decode(elem[i])`. |
| `mxp_quant_cfg` | Scale rule, scale-overflow policy, non-finite policy, element rounding. |
| `mxp_mx_operand` | Encoded operand view: block format, packed elements, packed scales. |
| `mxp_datapath` | Tier-2 parameters: accumulator format, rounding, fused group size, optional rounding of each group into a group format, denormals-are-zero. |

Packing layout (v0.1): the elements, and separately the scales, form a dense little-endian bit
stream. Code `i` occupies stream bits `[i·w, (i+1)·w)`, and stream bit `b` is bit `b mod 8` of
byte `b / 8`. The OCP specification does not prescribe a memory layout [V]. Other layouts (for
example 4-in-3-byte FP6, or interleaved scales) belong in a layout descriptor (Phase 4).

## 6. Numerical emulation strategy

- **Decoding.** Every format maps a code to an exact value `sig · 2^exp` (sig < 2^53) or a special
  class. INT formats use `sig = |integer|` and `exp = int_lsb_exp`, so integers and floats share
  one arithmetic path.
- **Rounding primitive.** `round_finite` works on any bit provider (a `(sig, exp, sticky)` value
  or the wide accumulator):
  1. It selects the target LSB: `max(top, emin) − (p − 1)` for floats, or the fixed integer LSB.
  2. It extracts the guard bit and the sticky bit.
  3. It applies one of six rounding directions.
  4. It renormalizes a carry out of the significand.
  5. It applies the overflow policy after rounding with unbounded exponent; this is OFP8 r1.1
     Appendix A semantics.
  6. It encodes the result.

  Subnormals, flush-to-zero, formats without zero, unsigned formats and integer wrap-around are
  all handled in this one function.
- **Products** are exact. Each product multiplies up to four significands (two elements, two
  scales); their widths must sum to at most 64 bits.
- **Sums** go to an exact fixed-point accumulator: separate positive and negative limb arrays, up
  to 5120 bits, sized per call from the formats' exponent ranges. NaN, ±Inf, invalid operations
  and signed zeros are tracked separately.
- **MXINT.** OCP INT8 is a two's-complement integer with LSB exponent −6. Products are exact
  integers and E8M0 scales shift exponents. Hardware integer accumulators are expressed through
  INT output formats with `MXP_OVF_WRAP` or saturation. The INT→FP conversion stages of designs
  like MANTA/MXITA need the Phase 3 intermediate-rounding stage.
- **MXFloat.** Any FLOAT descriptor, including custom bias, FN/FNUZ and no-subnormal scales, is
  supported. Scales may be non-powers of two (for example a UE4M3-like scale): division during
  quantization is exact long division with a sticky bit, and scale application in dot products is
  an exact significand product.
- **Scale selection** never uses floating-point `log2`. The OCP rule reads the exponent of `amax`
  exactly. The v1.1 `expAdj` rule checks saturation by actually rounding the block maximum. The
  no-clip and nearest rules round the exact quotient `amax / max_elem`. See
  [numerics.md](numerics.md).

## 7. Tier-2 extension plan (Phase 3)

Parameters to add to `mxp_datapath`. Each is motivated by a documented design, and each is
optional with an exact default:

| Parameter | Motivated by | Status |
|---|---|---|
| alignment reference and window (integer/fraction bits, extra alignment bits), handling of shifted-out bits (truncate, sticky, round-to-odd) | tensor cores [V]; MXDOTP window [V] | open as a generic parameter; MXDOTP's window shortcut is modelled in `models/mxdotp` |
| fused term count and grouping (late partial sums, odd/even grouping) | Khattak–Mikaitis [V]; MXDOTP 8, MXCore 32 [V] | `group` |
| intermediate rounding of a group sum before accumulation | MANTA/MXITA INT→FP32 cast and exponent addition [V] | `round_groups`, `group_fmt`, `group_rounding`; rounds the scaled sum, which equals cast-then-scale when the cast is exact and the scale is a power of two |
| scale application point (per product vs per block after rounding) | MANTA/MXITA exponent addition [V] | open: differs from the row above only when the cast is inexact and the scaled result is at or below the smallest normal |
| fixed-point accumulator (width, wrap/saturate) | integer MX accelerators | open as a generic parameter; MANTA's 21-bit register is modelled in `models/manta` |
| input DAZ, output FTZ, NaN canonicalization, signed-zero policy (+0 always) | MXDOTP regular path returns +0 [V] | `daz`, `flush_subnormals`, `zero_sign`; NaN results are always the canonical NaN |
| output requantization stage (block scale, element rounding, poisoning) | MXCore output quantizer [V] | open as a generic parameter; MXCore's stage is modelled in `models/mxcore` |

## 8. Roadmap and validation milestones

| Phase | Scope | Exit criteria |
|---|---|---|
| 2 (v0.1, done) | formats, rounding core, E8M0 and other scales, MXINT8 and MXFP4 (all OCP formats), block quantization, tier-1 reference, minimal tier 2, C API, tests, examples | Met. 47.3M exhaustive oracle checks over 792 float and 108 integer formats; binary32/16 vs host FPU in 4 rounding modes; MPFR cross-check of wide-range dots; ml_dtypes/gfloat/exact-rational golden vectors; ASan/UBSan clean; GCC 8.5 / GCC 14.2 / Clang 17. See [validation.md](validation.md). |
| 3a | tier-2 parameters of §7; decode tables and exact fast paths | Reproduce the published Khattak–Mikaitis configurations bit-exactly against vectors from their MATLAB models; fast paths differential-tested against the exact path; ≤ 5 ns/MAC for 8-bit formats. |
| 3b (MXDOTP, MXCore done) | first PULP tier-3 models: MXDOTP, then MXCore | Requires RTL-simulation vectors. 0 mismatches on ≥ 10^7 random plus directed vectors (specials, subnormals, cancellation, bypass path, all formats); scope documented in `models/mxdotp/VALIDATION.md` and `models/mxcore/VALIDATION.md`. |
| 3c (MANTA done) | MANTA (MXINT8) | Validated against RTL simulation with its designer's testbench: 41,472 BF16 outputs and 912 MXINT8 blocks, 0 mismatches ([models/manta](../models/manta/VALIDATION.md)). That is fewer vectors than 3b's 10^7, since the accelerator testbench is slow. |
| 3d | new MXFloat accelerator | Same procedure as 3b once vectors are available. |
| 4 | GVSoC integration | Example GVSoC component calling MXplore on encoded operands from simulated memory; CMake `find_package`/`FetchContent` integration; layout descriptors; C++ convenience header with cached format contexts; optional `vfdotpex`/ExSdotp tier-3 model to replace the chained emulation. |

## 9. Limitations and open decisions

- **Hardware models:** MXDOTP, MANTA and MXCore are validated against RTL simulation
  (`models/mxdotp`, `models/manta`, `models/mxcore`), each within the scope of its
  `VALIDATION.md`.
- **OCP version:** defaults follow v1.0, with v1.1 behaviour where v1.0 is silent (Inf → NaN
  scale, scale underflow clamp). Please confirm, or choose v1.1 `expAdj` as the default scale
  rule.
- **Ties for p = 1 formats (E8M0):** RNE uses significand parity including the implicit bit, so
  ties go away from zero, as in ml_dtypes and the usual `G & (L | S)` hardware logic. gfloat ties
  to the even code instead.
- **Signed zero in the reference:** follows IEEE sum rules. Hardware frequently returns +0, which
  `zero_sign = MXP_ZERO_POSITIVE` models.
- **Element codes under a NaN scale:** written as 0 (the specification says
  implementation-defined).
- **Licence header:** files carry `Apache-2.0` and "ETH Zurich and University of Bologna", the
  PULP software convention. Please confirm.
- **C++ wrapper:** not provided yet. The C API is directly usable from C++.
