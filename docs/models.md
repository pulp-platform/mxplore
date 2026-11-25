# Hardware Models

A hardware model reproduces one hardware revision bit for bit. It is a tier-2 datapath
configuration, or a documented extension of it, together with evidence. The models build as the
`mxplore_models` library (`mxplore::models`, CMake option `MXPLORE_BUILD_MODELS`).

| Model | Hardware | Validated against RTL simulation |
|---|---|---|
| [cvfpu MXDOTP](models/mxdotp.md) | cvfpu `pulp` `35cb37e`: FP8, FP6, FP4 and INT8 elements, FP32 or BF16 accumulator, six rounding modes | 10M operations, results and flags |
| [MANTA](models/manta.md) | MANTA MXINT8 matrix-multiply accelerator `0e804cb`: INT8 blocks, FP32 accumulation, BF16 or MXINT8 output | every output of 77 accelerator jobs |
| [MXCore](models/mxcore.md) | MXCore `gwaihir` `955ba9d`: MXDOTP with 32 FP8 or 64 FP4 elements on FP32, MXFP8, MXFP4 and BF16 output stage | 10M operations and 1M output blocks |

A model is added only when:

1. its semantics come from the RTL or a written datapath specification, never from assumptions;
2. its page records the RTL revision, the testbench and the vector statistics;
3. it reproduces every vector with zero mismatches within its documented scope, and RTL vectors
   are kept in `tests/data/` for regression.

```{toctree}
:hidden:

models/mxdotp
models/manta
models/mxcore
```
