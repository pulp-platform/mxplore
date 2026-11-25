# Getting Started

## Requirements

- CMake 3.16 or newer
- A C99 compiler and a C++17 compiler (tested with GCC 8.5, GCC 14 and Clang 17)
- Optional: MPFR and GMP, for the MPFR cross-check test

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

| CMake option | Default | Meaning |
|---|---|---|
| `MXPLORE_BUILD_TESTS` | on at top level | build the tests |
| `MXPLORE_BUILD_EXAMPLES` | on at top level | build the examples |
| `MXPLORE_BUILD_MODELS` | on | build the hardware models (`mxplore::models`) |
| `MXPLORE_WITH_MPFR` | on | build the MPFR cross-check test if MPFR is found |
| `MXPLORE_WARNINGS_AS_ERRORS` | off | treat compiler warnings as errors |

## Use it in a project

Add MXplore as a subdirectory, or install it and use `find_package`:

```cmake
add_subdirectory(mxplore)                 # or: find_package(mxplore REQUIRED)
target_link_libraries(app PRIVATE mxplore::mxplore)
target_link_libraries(app PRIVATE mxplore::models)   # hardware models, subdirectory builds only
```

The C API is declared in `mxplore/mxplore.h`, and each hardware model has its own header, such as
`mxcore/mxcore.h`.

## A first example

Quantize 64 values into MXFP4 and compute their exact dot product in binary32:

```c
#include "mxplore/mxplore.h"

const mxp_block_format bf = mxp_bfmt_ocp_mxfp4_e2m1();  /* E2M1 elements, E8M0 scales, k = 32 */
const mxp_quant_cfg cfg = mxp_quant_cfg_ocp();         /* OCP scale rule, nearest-even with saturation */
float x[64];                                            /* ... fill ... */
uint8_t elems[32], scales[2];
uint32_t flags = 0;
mxp_quantize_f32(&bf, &cfg, x, 64, elems, sizeof elems, scales, sizeof scales, &flags);

const mxp_mx_operand a = {&bf, elems, scales};
const mxp_format f32 = mxp_fmt_binary32();
uint64_t c;                                             /* binary32 bit pattern */
mxp_dot_exact(&a, &a, 64, NULL, 0, &f32, mxp_rounding_ieee(), &c, &flags);
```

The `examples/` directory holds complete programs:

| Example | Shows |
|---|---|
| `quantize.c` | block quantization and dequantization |
| `dot_tiers.c` | the same dot product at each tier |
| `custom_formats.c` | non-OCP element and scale formats |
| `accelerator_tile.cpp` | a simulator-style tile computation on encoded operands in memory |
