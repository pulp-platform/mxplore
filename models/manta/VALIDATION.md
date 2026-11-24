# MANTA model: validation

[manta.h](manta.h) computes MANTA's results as its RTL does:
- `mxp_manta_dot` computes one output element in FP32;
- `mxp_manta_to_bf16` is the BF16 output stage;
- `mxp_manta_quantize` is the MXINT8 output stage.

## Hardware revision

MANTA is an MXINT8 matrix-multiply accelerator developed at ETH Zurich. The model follows its RTL at commit `0e804cb`, which lives in an internal repository.

## Semantics

**One output element** of `C = A·B` over K inner products, with block size k (8, 16, 32 and 64 are validated, and 8 to 255 are legal):

1. **Block sums.** Each block of k products of int8 elements (weight 1, −128 included) is summed in a 21-bit signed register. The register wraps for sums beyond ±2^20, which happens only for k ≥ 64.
2. **Block terms.** A block term is its sum times `2^(sa + sb - 254)`. The scales `sa` and `sb` are E8M0 bytes without NaN, where 0xFF means 2^128. The term is exact, except that a term of 2^128 or more saturates to ±max normal and a term below 2^-126 flushes to +0.
3. **Accumulator start.** The FP32 accumulator starts at +0, at a BF16 bias, or at the FP32 result of the previous piece when K is split.
4. **Accumulation.** The terms are added to the accumulator one block at a time, in K order. Each addition:
   - rounds to nearest-even and saturates on overflow;
   - flushes a result below 2^-126 to +0;
   - reads a subnormal accumulator as zero;
   - returns +0 for every zero.

   An infinite accumulator stays infinite, and a NaN becomes the canonical NaN.

**BF16 output.** The accumulator is rounded to nearest-even. A finite value that rounds beyond the BF16 range saturates to ±max (0x7F7F). Inf and NaN are truncated.

**MXINT8 output**, for 32 BF16 values of one output row:
- The scale byte is `max(e_max - 6, 0)`, with `e_max` the largest BF16 exponent field.
- Each element is the value divided by `2^(scale - 127)`, rounded to nearest-even and clipped to ±127.
- This is OCP MXINT8 with the element factor 2^-6 folded into the scale, so the scale byte is 6 lower than OCP's.
- Subnormal inputs become 0. A block with an infinite or NaN input gets scale 249.

## Validation

The RTL was run on MANTA's own HWPE testbench in Questa 2023.4. The testbench and its inputs are internal and not part of this repository.

**Inputs:**
- 70 matmul jobs and 7 quantize-only jobs, covering:
  - the full scale range and extreme elements (−128, +127);
  - block sizes 8 to 255;
  - biases per row and per column, including subnormal, infinite and NaN values;
  - K split into two to eight pieces;
  - BF16 and MXINT8 outputs.
- Every job was also simulated with 5% and 12% memory stalls, and alone.

**Results for `0e804cb`.** Of 41,472 BF16 outputs, 672 MXINT8 matmul blocks and 240 quantize-only blocks, none differ from the model. Stalls and running alone change no output. The 21-bit wrap is covered by 352 of these outputs: three jobs whose elements are all −128, with k = 64, 128 and 255.

**Regression.** `tests/data/manta_rtl.txt` holds RTL results with their inputs:
- 149 output elements, taken from every BF16 job and covering each kind of value (saturated, zero, Inf/NaN, normal);
- all 240 quantize-only blocks.

`test_manta` checks the model against these vectors. It also checks two things against independent algorithms:
- the quantizer against MXplore's OCP quantizer on 200,000 random blocks without subnormals;
- the 21-bit formulation against the plain tier-2 configuration on 20,000 dot products.

## Not covered

- **Job limits.** The hardware supports at most 64 blocks along K and needs K to be a multiple of 4. Outside these limits it stops with an assertion in simulation and hangs in silicon. The model computes any size.
- **Everything outside the arithmetic:** tiling, the memory layout, register programming and timing.
