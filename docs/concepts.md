# Concepts

## Three tiers

| Tier | Function | Meaning |
|---|---|---|
| 1. Mathematical reference | `mxp_dot_exact` | the exact sum, rounded once to the output format |
| 2. Configurable arithmetic | `mxp_dot_datapath` | a parameterized datapath: fused groups added into an accumulator format |
| 3. Hardware model | `models/` | one accelerator, bit for bit, validated against its RTL ([Hardware Models](models.md)) |

The OCP specification leaves the precision and order of dot products implementation-defined.
Tier 1 is therefore a reference, not a claim about any hardware.

## Formats

An `mxp_format` describes only what each code of an element or scale format means. Rounding is a
separate policy. Build descriptors with `mxp_format_float()` or `mxp_format_int()`, or use a
preset. `mxp_format_check()` accepts a descriptor only if every code is defined, and returns
`MXP_ERR_INVALID` for inconsistent fields or `MXP_ERR_UNSUPPORTED` outside the limits below.

| Field | Meaning |
|---|---|
| `kind` | `MXP_KIND_FLOAT` or `MXP_KIND_INT` |
| `has_sign` | 1 if the code has a sign bit |
| `exp_bits`, `man_bits` | exponent and mantissa field widths; for integers, `man_bits` is the magnitude width |
| `specials` | `NONE` (all codes finite), `IEEE` (Inf and NaN), `FN` (NaN at all ones) or `FNUZ` (NaN in place of −0) |
| `subnormals` | 1 if exponent field 0 holds subnormals; 0 makes it a normal binade, so the format has no zero (E8M0) |
| `bias` | exponent bias |
| `int_encoding` | `MXP_INT_TWOS_COMPLEMENT` or `MXP_INT_SIGN_MAGNITUDE` for signed integers |
| `int_symmetric` | 1 to keep encoding away from the most negative two's-complement code (OCP INT8) |
| `int_lsb_exp` | an integer code represents `integer * 2^int_lsb_exp` |

A floating-point code is laid out as sign, exponent field and mantissa field, from MSB to LSB, and
decoded by the first rule that applies:

| Condition | Value |
|---|---|
| `IEEE`, exponent field all ones | ±Inf if the mantissa is 0, otherwise NaN |
| `FN`, exponent and mantissa fields all ones | NaN |
| `FNUZ`, sign 1 and all other bits 0 | NaN |
| `subnormals` = 1, exponent field 0 | `(-1)^s * 0.m * 2^(1 - bias)` |
| otherwise | `(-1)^s * 1.m * 2^(e - bias)` |

Floating-point formats allow 1 to 11 exponent bits, up to 52 mantissa bits, 64 bits in total and
`|bias| <= 4096`, and every value must be exact in binary64. Integer formats are 1 to 32 bits wide.
Formats inside blocks are at most 32 bits wide, with at most 24 significand bits.

| Preset | Format | Largest value | Specials |
|---|---|---|---|
| `mxp_fmt_binary64/32/16()`, `mxp_fmt_bfloat16()` | IEEE 754 and bfloat16 | | IEEE |
| `mxp_fmt_ocp_e5m2()` | E5M2, bias 15 | 57344 | IEEE |
| `mxp_fmt_ocp_e4m3()` | E4M3, bias 7 | 448 | FN |
| `mxp_fmt_ocp_e3m2()`, `mxp_fmt_ocp_e2m3()`, `mxp_fmt_ocp_e2m1()` | FP6 and FP4, biases 3, 1, 1 | 28, 7.5, 6 | none |
| `mxp_fmt_ocp_e8m0()` | unsigned E8M0, bias 127, no zero | 2^127 | NaN at 0xFF |
| `mxp_fmt_ocp_int8()` | 8-bit two's complement, LSB 2^-6, symmetric | 127/64 | none |
| `mxp_fmt_e4m3fnuz()`, `mxp_fmt_e5m2fnuz()` | E4M3 bias 8, E5M2 bias 16 | 240, 57344 | FNUZ |

Encoding produces the canonical NaN of the target: the positive quiet NaN for IEEE formats, the
positive all-ones code for FN formats and 0x80 for FNUZ formats. A format without NaN receives
code 0 and `MXP_FLAG_INVALID`.

## Rounding

Every conversion rounds an exact value once, under an `mxp_rounding` policy:

| Field | Values |
|---|---|
| `mode` | `NEAREST_EVEN`, `NEAREST_AWAY`, `TOWARD_ZERO`, `UP`, `DOWN`, `ODD` (the result LSB is ORed with "inexact") |
| `overflow` | `SATURATE` (±max finite), `SPECIAL` (IEEE: ±Inf when rounding away from zero, else ±max), `WRAP` (integers only) |
| `flush_subnormals` | 1: results below the smallest normal become ±0 |
| `zero_sign` | `IEEE`: a zero result keeps the sign of the exact value; `POSITIVE`: every zero is +0 |

- Overflow is decided after rounding with an unbounded exponent range, as in OFP8 r1.1: for E4M3,
  values up to 464 round to 448 and larger values overflow.
- Under `SPECIAL`, formats without Inf return NaN, and formats with neither Inf nor NaN return
  ±max. Under `SATURATE`, infinite inputs also saturate.
- E8M0 has a single significand bit, so nearest-even ties go away from zero (3.0 becomes 4.0). For
  a format without zero, zero and values below the minimum return the minimum.

| Flag | Raised when |
|---|---|
| `MXP_FLAG_INEXACT` | the result differs from the exact value |
| `MXP_FLAG_UNDERFLOW` | the exact value is below the smallest normal and the result is inexact |
| `MXP_FLAG_OVERFLOW` | the overflow path was taken |
| `MXP_FLAG_INVALID` | NaN into a format without NaN, ±Inf into an integer, 0·∞, or ∞ − ∞ |

## Blocks and quantization

An `mxp_block_format` pairs an element format, a scale format and a block size k. Element i has
the value `decode(scale[i / k]) * decode(elem[i])`. Codes are packed densely and little-endian:
code i occupies bits `[i * width, (i + 1) * width)` of the stream (`mxp_pack()`).

`mxp_quantize_f32()` and `mxp_quantize_f64()` quantize each block of k inputs under an
`mxp_quant_cfg`; `mxp_quant_cfg_ocp()` gives the OCP defaults.

1. **Inf and NaN.** By default (`MXP_NONFINITE_NAN_SCALE`) the block gets a NaN scale and all its
   element codes are 0. With `MXP_NONFINITE_ELEMENTWISE`, only NaN does, and infinities are
   encoded per element.
2. **Scale.** From the largest finite magnitude `amax`, with `emax_elem` the exponent of the
   largest element value:

   | Rule | Scale X |
   |---|---|
   | `MXP_SCALE_OCP` | `2^(floor(log2 amax) - emax_elem)` (OCP MX v1.0) |
   | `MXP_SCALE_OCP_EXPADJ` | as above, doubled when `amax / X` would saturate (MX v1.1 `expAdj`) |
   | `MXP_SCALE_NO_CLIP` | the smallest representable X with `amax / X <= max_elem` |
   | `MXP_SCALE_NEAREST` | `amax / max_elem` rounded to nearest-even, for non-power-of-two scales |

   An all-zero block and a scale underflow give the smallest scale. A scale overflow gives the
   largest scale, or a NaN scale if `scale_overflow` is `SPECIAL`.
3. **Elements.** Each element is `V / X`, rounded once with `cfg.elem`; the OCP default is
   nearest-even with saturation.

## Dot products

An `mxp_mx_operand` points to a block format, its packed elements and its scales. The element
formats, scale formats and block sizes of the two operands may differ.

- **Tier 1:** `mxp_dot_exact()` returns `round(sum(a[i] * b[i]) + c)`, rounded once, where the
  addend `c` is an optional code in any format.
- **Tier 2:** `mxp_dot_datapath()` starts from `acc = decode(acc_in)` and, for each run of `group`
  consecutive products, computes `acc = round(acc + g)` with `g` the exact sum of the run.
  Zero-initialize `mxp_datapath`, then set the fields you need:

  | Field | Meaning |
  |---|---|
  | `acc`, `acc_rounding` | accumulator format and its rounding |
  | `group` | products per run; 1 is a chain of fused multiply-adds, 0 is a single run |
  | `round_groups`, `group_fmt`, `group_rounding` | first round each run into `group_fmt`, as when a block result is converted before an adder |
  | `daz` | read a subnormal accumulator or rounded run as zero (denormals-are-zero) |

The result is NaN if any factor is NaN, for 0·∞ and for +∞ + −∞, and ±Inf if a product is
infinite. A NaN scale makes its whole block NaN. Zero results follow the IEEE 754 sum rules;
hardware often differs, which the hardware models reproduce.
