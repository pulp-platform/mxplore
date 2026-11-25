# MANTA

MANTA is an MXINT8 matrix multiplication accelerator developed at ETH Zurich. This model
follows RTL commit `0e804cb` from the internal MANTA repository.

Include `manta/manta.h`:

| Function | Output |
|---|---|
| `mxp_manta_dot()` | One FP32 matrix product element |
| `mxp_manta_to_bf16()` | One BF16 value from an FP32 result |
| `mxp_manta_quantize()` | One MXINT8 block from 32 BF16 values in an output row |

## Arithmetic

MANTA computes one output element by processing the products in block order:

1. Sum each block's signed 8-bit products in a 21-bit signed register. The sum wraps on
   overflow. The element weight is 1, and −128 is permitted.
2. Multiply that sum by `2^(sa + sb - 254)`. The two E8M0 scale bytes use `0xFF` for 2^128.
   A term with magnitude at least 2^128 saturates to the largest finite FP32 magnitude.
   A term with magnitude below 2^-126 flushes to +0.
3. Add each term to an FP32 accumulator initialized with +0, a BF16 bias, or a previous FP32
   partial result. Each addition rounds to nearest-even and saturates on overflow. Subnormal
   accumulator inputs behave as zero. Subnormal outputs and signed zeros become +0. An infinite
   accumulator stays infinite, and NaN becomes the canonical NaN.

## Output conversion

BF16 conversion rounds to nearest-even and saturates finite overflow. It truncates infinities
and NaNs to their upper 16 bits.

MXINT8 uses the largest BF16 exponent field `e_max` to choose the scale byte
`max(e_max - 6, 0)`. It divides by `2^(scale - 127)`, rounds to nearest-even, and clips to ±127.
The scale incorporates the OCP MXINT8 element factor of 2^-6. Subnormal inputs become zero.
A block with an infinity or NaN gets scale byte 249.

## Scope and tests

MANTA hardware requires the inner dimension to be a multiple of four and supports up to 64
blocks along that dimension. The model implements the arithmetic for block sizes 8–255.
Tiling, memory layout, register programming, and timing are outside its scope.

Run `ctest --test-dir build -R test_manta` to check the model against the repository's RTL vectors.
The hardware testbench is internal.
