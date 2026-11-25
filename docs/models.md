# Hardware models

A hardware model reproduces the arithmetic of a specific RTL configuration. To use the models,
enable `MXPLORE_BUILD_MODELS` (on by default) and link `mxplore::models` in a subdirectory build.

| Model | Supported arithmetic |
|---|---|
| [cvfpu MXDOTP](models/mxdotp.md) | Dot products with FP8, FP6, FP4, or INT8 elements and FP32 or BF16 accumulation |
| [MANTA](models/manta.md) | MXINT8 matrix multiplication with FP32 accumulation and BF16 or MXINT8 output |
| [MXCore](models/mxcore.md) | Dot products over 32 FP8 or 64 FP4 pairs, with FP32 accumulation and MXFP8, MXFP4, or BF16 output |

```{toctree}
:hidden:

models/mxdotp
models/manta
models/mxcore
```
