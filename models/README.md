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

| Candidate | Public source | Status |
|---|---|---|
| MXCore | RTL + Python golden model | tier 2 reproduces the golden model except one zero-sign case, which is the MXDOTP shortcut ([validation](../docs/validation.md#mxcore-golden-model)); needs RTL vectors and a new output-scale kind |
| MANTA (MXINT8) | none; informal description from its designer | per-block integer sum, then FP32 accumulation: likely tier 2 with `group` = 32 and a binary32 accumulator; INT8 weight, scale-application edge cases and FP32 adder details are open; needs RTL or vectors |
| ExSdotp (cvfpu) | RTL + paper | feasible; would replace GVSoC's chained `vfdotpex` emulation |
