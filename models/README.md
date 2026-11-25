# Hardware models (tier 3)

A model reproduces one hardware revision bit for bit. It is a tier-2 datapath configuration, or a
documented extension of it, together with **evidence**.

A model is added only when:

1. its semantics come from RTL or a written datapath specification, never from assumptions;
2. it ships a `VALIDATION.md` with the RTL revision, the testbench and the vector statistics (see
   [docs/validation.md](../docs/validation.md));
3. it reproduces every vector with zero mismatches within its documented scope.

The models build as the `mxplore_models` library (`mxplore::models`; CMake option
`MXPLORE_BUILD_MODELS`, on by default).

| Model | Hardware | Status |
|---|---|---|
| [`mxdotp/`](mxdotp/VALIDATION.md) | cvfpu MXDOTP (`pulp` `35cb37e`): FP8, FP6, FP4 and INT8 elements, FP32 or BF16 accumulator, six rounding modes | matches RTL simulation in results and flags |
| [`manta/`](manta/VALIDATION.md) | MANTA MXINT8 matrix-multiply accelerator (`0e804cb`): INT8 blocks, FP32 accumulation, BF16 or MXINT8 output | matches RTL simulation in every output |
| [`mxcore/`](mxcore/VALIDATION.md) | MXCore (`gwaihir` `955ba9d`): MXDOTP with 32 FP8 or 64 FP4 elements on an FP32 accumulator in six rounding modes; MXFP8, MXFP4 and BF16 output stage | matches RTL simulation of the dot-product unit and the output stage |

| Candidate | Public source | Status |
|---|---|---|
| ExSdotp (cvfpu) | RTL + paper | feasible; would replace GVSoC's chained `vfdotpex` emulation |
