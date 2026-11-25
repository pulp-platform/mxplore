# Numerical semantics

Every conversion in MXplore is a **single rounding of an exact value**. Inputs are decoded
exactly. Products are exact integer multiplications. Sums use an exact fixed-point accumulator.
No host floating-point arithmetic, rounding mode or exception state is involved.

## Rounding (`mxp_rounding`)

| Field | Values |
|---|---|
| `mode` | `NEAREST_EVEN`, `NEAREST_AWAY`, `TOWARD_ZERO`, `UP` (toward +∞), `DOWN` (toward −∞), `ODD` (jam: the result LSB is ORed with "inexact") |
| `overflow` | `SATURATE`, `SPECIAL`, `WRAP` (two's complement and unsigned INT targets only) |
| `flush_subnormals` | 1: results whose exact magnitude is below the smallest normal become ±0 (tininess before rounding) |
| `zero_sign` | `IEEE` (default): a zero result carries the sign of the exact value, or the sum rules below; `POSITIVE`: every zero result is +0 |

**Algorithm.** Let `t` be the exponent of the most significant bit of the exact magnitude.

1. **Target LSB.** For floating-point targets it is `max(t, emin) − (p − 1)`. For integer targets
   it is `int_lsb_exp`.
2. **Guard and sticky.** The guard bit is the bit just below the target LSB. The sticky bit is the
   OR of everything below the guard bit.
3. **Increment rule.**
   - Round-to-nearest-even: increment when `guard && (sticky || lsb)`.
   - Round-to-nearest-away: increment when `guard`.
   - Directed modes: increment when the result is inexact and the direction points away from zero.
4. **Carry.** A carry out of the significand renormalizes the result.

For formats with p = 1 (E8M0), the significand LSB is always 1, so nearest-even ties go away
from zero (3.0 → 4.0, the same as ml_dtypes). gfloat instead ties to the even code (3.0 → 2.0).

**Overflow** is decided *after* rounding with unbounded exponent range. This is OFP8 r1.1
Appendix A semantics: for E4M3, `448 < x ≤ 464` rounds to 448 and larger values overflow; for
E5M2, values ≥ 61440 overflow. On overflow:

- **`SATURATE`:** ±max finite. Infinite inputs also saturate, matching the OFP8 SAT column.
- **`SPECIAL`:** IEEE 754 behaviour.
  - The result is ±Inf if the rounding direction is away from zero: nearest modes, `UP` for
    positive values, `DOWN` for negative values. Otherwise it is ±max.
  - Formats without Inf return NaN instead, the OFP8 NONSAT behaviour for E4M3. Formats with
    neither Inf nor NaN return ±max.
- **`WRAP`:** the rounded integer modulo 2^width.

**Other ranges and zeros.**

- **Unsigned formats.** Negative values that do not round to zero are out of range and take the
  overflow path toward the low end. `SATURATE` gives code 0; `SPECIAL` gives NaN when available.
- **Formats without zero (E8M0).** Positive values below the minimum, and zero itself, return the
  minimum with `UNDERFLOW | INEXACT`.
- **Zero results.** They carry the sign of the exact value when the format has −0 and
  `zero_sign` is `IEEE`. Two's complement, FNUZ and unsigned formats return +0.

**Flags** (`MXP_FLAG_*`, ORed into the caller's word):

| Flag | Raised when |
|---|---|
| `INEXACT` | the result differs from the exact value |
| `UNDERFLOW` | the exact value is tiny (below 2^emin) and the result is inexact |
| `OVERFLOW` | the overflow path was taken, including Inf saturated or turned into NaN |
| `INVALID` | NaN into a format without NaN, ±Inf into an integer, 0·∞, or ∞ − ∞ |

**Special inputs.**

- **NaN** returns the canonical NaN of the target ([formats.md](formats.md)).
- **±Inf** stays ±Inf under `SPECIAL` when the target has infinities. Otherwise it follows the
  overflow policy.

Validated by the exhaustive oracle in `tests/test_round_exhaustive.cpp` for every combination of
mode, overflow policy, flush flag and zero-sign policy.

## Block quantization (`mxp_quantize_f32/f64`)

For each block of `k` inputs (the last block may be partial):

1. **Non-finite inputs.**
   - With `MXP_NONFINITE_NAN_SCALE` (the default), a NaN or Inf gives a NaN scale, as in MX
     v1.1. All element codes of that block are written as 0; the spec says "implementation
     defined".
   - With `MXP_NONFINITE_ELEMENTWISE`, a NaN still gives a NaN scale. Infinities are encoded per
     element and the scale is computed from the finite values.
2. **`amax`** is the largest finite magnitude. It is compared exactly.
3. **Scale rules** (`mxp_scale_rule`). Here `emax_elem = ⌊log2(max finite element)⌋`: E4M3 8,
   E5M2 15, E3M2 4, E2M3 2, E2M1 2, INT8 0.

   | Rule | Scale X | Source |
   |---|---|---|
   | `MXP_SCALE_OCP` | `2^(⌊log2 amax⌋ − emax_elem)`, from the exponent bits of `amax` | OCP MX v1.0 §6.3 |
   | `MXP_SCALE_OCP_EXPADJ` | as above, ×2 when `amax / X`, rounded to the element format with the element rounding, would saturate | MX v1.1 §6.3 `expAdj`, Eq. 4 generalized to every element format |
   | `MXP_SCALE_NO_CLIP` | smallest representable X with `amax / X ≤ max_elem` (exact quotient rounded up) | any scale format |
   | `MXP_SCALE_NEAREST` | `amax / max_elem` rounded to nearest-even in the scale format | for non-power-of-two scales |

4. **Edge cases.**
   - **All-zero block:** the smallest positive scale (E8M0: 2^-127), as in gfloat, microxcaling
     and pychop. v1.1 requires only "non-NaN".
   - **Scale underflow:** the smallest positive scale (v1.1).
   - **Scale overflow** (v1.1: implementation-defined): `scale_overflow = SATURATE` uses the
     largest scale and the elements saturate; `SPECIAL` writes a NaN scale (microxcaling
     behaviour).
5. **Elements.** `P_i = round(V_i / X)` with `cfg.elem`. The default, nearest-even with
   saturation, is OCP's "clamped to the max normal". Division by a non-power-of-two scale is an
   exact integer long division with a sticky bit, so it is rounded only once.

## Dot products

The value of element `i` of an operand is `X[i / k] · P[i]`. Element formats, scale formats and
block sizes may differ between the operands (OCP MX §6.1).

- **Tier 1, `mxp_dot_exact`:** `round(Σ_i a_i·b_i + c)`, rounded once, where `c` is an optional
  addend given as a code in any format.
- **Tier 2, `mxp_dot_datapath`:** starting from `acc = decode(acc_in)`, for each run of `group`
  consecutive products starting at element 0: `acc = round_acc(acc + g)`, where `g` is the exact
  sum `Σ_run a_i·b_i`. Runs are independent of block boundaries, and `group = 0` means a single
  run. Zero-initialize `mxp_datapath`; the fields below then keep this exact behaviour.
  - `group = 1` reproduces a chain of fused multiply-adds.
  - `group = k` reproduces per-block fused accumulation.
  - `round_groups = 1` first rounds `g` into `group_fmt` with `group_rounding`. Each run is then
    rounded twice, into the group format and into the accumulator, as when a block result is
    converted to a float format (for example a scaled integer block sum into binary32) before an
    adder.
  - `daz = 1` reads a subnormal accumulator, or a subnormal rounded `g`, as a zero of the same
    sign before the addition (denormals-are-zero). It raises no flag.

**Special values.**

- The result is NaN if any factor is NaN, or for 0·∞ and +∞ + −∞ (both raise `INVALID`).
- Otherwise it is ±Inf if any product is infinite.
- A NaN scale makes its whole block NaN (OCP §5.1).

**Signed zero.** If the exact sum is zero and every term was a zero of the same sign, the result
has that sign. Otherwise it is +0, or −0 when rounding `DOWN`, following IEEE 754 sum rules. An
empty sum is +0. A nonzero sum that rounds to zero keeps its own sign. Hardware differs. MXDOTP
returns +0 for exact zeros, even when rounding `DOWN`. It also returns the accumulator unchanged,
including the sign of a zero accumulator, when the products lie far below it.
[models/mxdotp](../models/mxdotp/VALIDATION.md) models both. MXCore's unit and its golden model have
the same shortcut with a bound of 72 instead of 70, modelled in
[models/mxcore](../models/mxcore/VALIDATION.md).

## Divergences from other libraries

| Case | MXplore | Others |
|---|---|---|
| E8M0 nearest-even tie | away from zero | ml_dtypes: same; gfloat: even code |
| Encoding 0 into E8M0 | 2^-127, `UNDERFLOW` | ml_dtypes: NaN |
| NaN into FP6/FP4 | code 0, `INVALID` | ml_dtypes: the −0 code |
| MXINT8 −2.0 | never produced by `mxp_fmt_ocp_int8()`; use `mxp_format_int(8, -6, 1, MXP_INT_TWOS_COMPLEMENT, 0)` for the asymmetric variant | gfloat, pychop: produced |
| Inf in a block | NaN scale | gfloat, pychop: scale 2^127 with saturation |
| Default element rounding | nearest-even | microxcaling: ties away from zero |
| Zero accumulator plus a block below 2^-185 (tier 2) | the sign of the rounded tiny sum | MXCore PyGolden and the MXDOTP and MXCore RTL: the accumulator is kept, including its sign (modelled in `models/mxdotp` and `models/mxcore`) |
