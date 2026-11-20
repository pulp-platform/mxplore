# Hardware models (tier 3)

This directory will hold accelerator-specific execution models. A model is a tier-2 datapath
configuration, or a documented extension of it, together with **evidence** that it reproduces a
specific hardware revision bit for bit.

A model is added only when:

1. its semantics come from RTL or a written datapath specification, never from assumptions;
2. it ships a `VALIDATION.md` with the RTL revision, the testbench and the vector statistics (see
   [docs/validation.md](../docs/validation.md));
3. it reproduces every vector with zero mismatches within its documented scope.

There are no models yet.

| Candidate | Public source | Status |
|---|---|---|
| MXDOTP (Snitch/cvfpu) | RTL: cvfpu `feature/mxdotp`, `pulp` | feasible; needs RTL-simulation vectors |
| MXCore | RTL + Python golden model | tier 2 (`group` = VS) reproduces the golden model except one zero-sign case ([validation](../docs/validation.md#mxcore-golden-model)); needs RTL vectors, a bypass/zero-sign option and a new output-scale kind |
| MANTA (MXINT8) | none; informal description from its designer | per-block integer sum, then FP32 accumulation: likely tier 2 with `group` = 32 and a binary32 accumulator; INT8 weight, scale-application edge cases and FP32 adder details are open; needs RTL or vectors |
| ExSdotp (cvfpu) | RTL + paper | feasible; would replace GVSoC's chained `vfdotpex` emulation |
