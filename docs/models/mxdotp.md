# cvfpu MXDOTP

Use `mxp_mxdotp()` from `mxdotp/mxdotp.h` to compute one cvfpu MXDOTP operation and its
status flags. The model follows [cvfpu](https://github.com/pulp-platform/cvfpu) branch `pulp`,
commit `35cb37e`, at `fpnew_mxdotp_multi_wrapper`.

## Supported configuration

The model uses a 64-bit lane, `VectorSize` 8, and FP6 unroll 8. The accumulator and result are
FP32 or BF16, with six rounding modes.

| Source | Element pairs per operation |
|---|---|
| FP8 (E5M2 or E4M3), INT8 | 8 |
| FP4 (E2M1) | 16 |
| FP6 (E3M2 or E2M3) | A 32-element block spans three operations: indices 0–9, 10–20, and 21–31. |

FP formats use the OCP element encodings. INT8 uses two's complement at weight 1 and includes
−128. Scales are E8M0, with `0xFF` encoding NaN.

## Arithmetic

The operation computes `acc + 2^(sa + sb - 254) * sum(a[i] * b[i])`. The RTL chooses a path
based on the inputs and the accumulator's position relative to the 95-bit product window.

1. **Special inputs.** In order, return canonical quiet NaN and raise invalid for 0 × ∞.
   Otherwise, a NaN input returns canonical quiet NaN, with invalid only for a signaling NaN
   element or accumulator. Opposite infinities then give canonical quiet NaN and invalid.
   A remaining infinity is returned with its sign.
2. **Accumulator shortcut.** Let `E` be the accumulator's exponent field, incremented by one if
   it is subnormal, or zero for a zero accumulator. With `shift = E - sa - sb + 138`, return the
   accumulator unchanged if `shift > 70`, raising inexact for a nonzero product sum. Also return
   it unchanged, with no flags, if `shift < -24` and the product sum is zero.
3. **Regular path.** Compute the exact sum and round once. Exact zero returns +0. An inexact
   zero keeps the sign of the sum. Inexact subnormal or zero outputs raise underflow.

The upper shortcut can differ from correctly rounded results by one ulp in RTZ, RDN, RUP, and
ROD. It preserves a zero accumulator where rounding might produce the smallest subnormal.
Both shortcuts can preserve −0 and never raise underflow. On the regular path, underflow
depends on the delivered result. Quiet NaN takes precedence over opposite infinities when
deciding invalid.

## Scope and tests

The model covers this configuration's arithmetic. Other cvfpu configurations, operation
decoding and operand NaN-boxing checks in `fpnew_top`, and stochastic rounding are outside its
scope.

Run `ctest --test-dir build -R test_mxdotp` to check the saved RTL vectors. To run the RTL
testbench itself, use Questa:

```sh
models/mxdotp/rtl/run.sh 1 100000
```

Verilator 5.020 treats the scale slice as signed in this RTL revision, which changes how it
handles the `0xFF` NaN scale.
