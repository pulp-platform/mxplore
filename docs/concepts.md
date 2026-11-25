# Formats and arithmetic

## Dot products

Choose the implementation based on how you want accumulation to work.

| Use | When to choose it |
|---|---|
| `mxp_dot_exact()` | Compute a numerical reference. It sums all products and an optional addend exactly, then rounds once to the output format. |
| `mxp_dot_datapath()` | Explore an accumulator format, rounding policy, or number of products per accumulation step. |
| [Hardware models](models.md) | Reproduce the arithmetic of a specific RTL configuration. |

The Open Compute Project (OCP) MX specification leaves precision and accumulation order up to
the implementation.
Both generic functions take `mxp_mx_operand` inputs. Each operand supplies its own block format,
packed elements, and packed scales.

For `mxp_dot_datapath()`, zero-initialize an `mxp_datapath`, then set `acc` and `acc_rounding`.
Set `group` to the number of products to sum per step. Use `1` for a chain of fused multiply-adds
or `0` to put all products in one group. Each step adds the group sum to the accumulator and
rounds to `acc`. To round the group sum before adding it, enable `round_groups` and set `group_fmt`
and `group_rounding`. Enable `daz` to read subnormal accumulator values and rounded group sums as
zero.

## Element and scale formats

An `mxp_format` defines how to decode an element or scale. Use a preset such as
`mxp_fmt_ocp_e4m3()` or `mxp_fmt_binary32()`, or create a custom format with `mxp_format_float()`
or `mxp_format_int()`. Call `mxp_format_check()` to check a custom descriptor.

| Fields | What they control |
|---|---|
| `kind`, `has_sign` | Floating-point or integer encoding, and whether a sign bit is present |
| `exp_bits`, `man_bits`, `bias` | Floating-point field widths and exponent bias. For integers, `man_bits` is the magnitude width. |
| `specials`, `subnormals` | Special codes and whether an exponent field of zero encodes subnormals and zero. E8M0 has no zero code. |
| `int_encoding`, `int_symmetric` | Two's complement or sign-magnitude, and whether encoding excludes the most negative two's-complement value |
| `int_lsb_exp` | The exponent of the integer's implicit scale. A code represents `integer * 2^int_lsb_exp`. |

Floating-point codes place the sign, exponent, and mantissa in that order from most to least
significant bit. The `specials` policy selects all-finite (`NONE`), IEEE infinity and NaN
(`IEEE`), NaN at all-ones exponent and mantissa (`FN`), or NaN in place of negative zero (`FNUZ`).

Floating-point formats support 1–11 exponent bits, up to 52 mantissa bits, up to 64 bits total,
and `|bias| <= 4096`. All finite values must be exactly representable in binary64. Integer
formats support 1–32 bits. Element and scale formats used in blocks are limited to 32 bits and
24 significand bits.

## Blocks and quantization

A block shares one scale across `k` elements. Element `i` decodes to
`decode(scale[i / k]) * decode(elem[i])`. MXplore packs each stream densely in little-endian bit
order. Use `mxp_elem_bytes()` and `mxp_scale_bytes()` to size the buffers.

Call `mxp_quantize_f32()` or `mxp_quantize_f64()` to quantize input values. With
`mxp_quant_cfg_ocp()`, MXplore selects one scale per block and rounds each scaled element to
nearest-even with saturation. If the scale format supports NaN, a block with a NaN or infinity
gets a NaN scale and zero element codes. Use `MXP_NONFINITE_ELEMENTWISE` to encode infinities
per element instead.

| Scale rule | How it chooses a scale from the largest finite magnitude |
|---|---|
| `MXP_SCALE_OCP` | Use `2^(floor(log2(amax)) - emax)`, where `amax` is the largest magnitude and `emax` is the largest element exponent. |
| `MXP_SCALE_OCP_EXPADJ` | Start with the OCP scale and double it if the scaled magnitude would saturate. |
| `MXP_SCALE_NO_CLIP` | Pick the smallest representable scale that fits the largest magnitude. |
| `MXP_SCALE_NEAREST` | Divide the largest magnitude by the largest element value and round to the nearest scale, with ties to even. |

## Rounding and exception flags

Conversions round once using `mxp_rounding`. Choose nearest-even, nearest-away, toward zero,
toward positive or negative infinity, or round-to-odd. The policy also controls whether to
flush subnormal results to zero or force zero to be positive. On overflow, choose saturation,
format-specific infinity or NaN handling, or wrapping for integers.

| Flag | When it is raised for a conversion |
|---|---|
| `MXP_FLAG_INEXACT` | The result differs from the exact value. |
| `MXP_FLAG_UNDERFLOW` | The exact magnitude is below the smallest normal value and the result is inexact. |
| `MXP_FLAG_OVERFLOW` | The result follows the overflow policy. |
| `MXP_FLAG_INVALID` | The target cannot represent an input NaN, or an infinity is converted to an integer. |
