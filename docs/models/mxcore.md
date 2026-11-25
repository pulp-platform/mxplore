# MXCore

This model follows [MXCore](https://github.com/pulp-platform/MXCore) branch `gwaihir`, commit
`955ba9d`. Include `mxcore/mxcore.h`:

| Function | Output |
|---|---|
| `mxp_mxcore_dotp()` | One processing element's FP32 dot-product result |
| `mxp_mxcore_quantize()` | One MXFP8 or MXFP4 block from 32 FP32 values |
| `mxp_mxcore_to_bf16()` | One BF16 value from an FP32 result |

## Dot product

The processing element uses `fpnew_mxdotp_multi_opt` with 256-bit operands and an FP32
accumulator. One call handles 32 FP8 (E5M2 or E4M3) or 64 FP4 (E2M1) element pairs and two
E8M0 scales. Pass the previous result as the accumulator for each step of a longer dot product.

The arithmetic follows [cvfpu MXDOTP](mxdotp.md#arithmetic) with a 97-bit product window.
MXCore returns the accumulator unchanged when `shift > 72`. The lower shortcut stays at
`shift < -24` for a zero product sum. MXCore exposes no status flags.

Pass each element as a separate code. The RTL packs two FP4 elements per byte, with the even
index in the low nibble.

## Output conversion

The block quantizer uses `Saturate = 1` and `BlockSize = 32`. It sets the scale byte to
`max(e_max - emax, 0)`, where `e_max` is the largest FP32 exponent field and `emax` is 15 for
E5M2, 8 for E4M3, or 2 for E2M1. It divides each value by `2^(scale - 127)`, rounds to
nearest-even, and saturates on overflow.

- Infinities saturate. NaNs become signed `0x7D` (E5M2), signed `0x7F` (E4M3), or signed zero
  (E2M1). Zero keeps its sign.
- With poisoning enabled, a block with an infinity or NaN uses positive NaN element codes for
  MXFP8. For MXFP4, it uses zero element codes and scale `0xFF`.
- For a subnormal output element, the RTL discards bits before computing the sticky bit, so
  some values just above a tie round as ties. An FP32 subnormal input that falls in the normal
  element range is treated as `2^-126 + |x|`, with no exponent carry on round-up.

BF16 conversion rounds to nearest-even. Overflow becomes infinity. NaNs become `0x7FC0` with
the input sign.

## Scope and tests

The model covers one processing element's dot-product arithmetic and the output conversions.
Data movement, tiling, bias preload, register programming, and timing are outside its scope.
This configuration has no INT8 or FP6 input or BF16 accumulator.

Run `ctest --test-dir build -R test_mxcore` to check the saved vectors. Use the Questa
testbenches to compare the dot-product and block quantizer against the RTL:

```sh
models/mxcore/rtl/run.sh 1 100000
models/mxcore/rtl/run_quant.sh 1 100000
```
