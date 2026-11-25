# Quickstart

## Requirements

- CMake 3.16 or newer
- C99 and C++17 compilers
- MPFR and GMP for the optional cross-check test

## Build and run an example

Run these commands from the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/examples/quantize
```

`quantize` converts a block to MXFP4 and MXINT8 and prints the scale and element codes.

## Add MXplore to a CMake project

If you have an MXplore checkout in your project, add it as a subdirectory:

```cmake
add_subdirectory(mxplore)
target_link_libraries(app PRIVATE mxplore::mxplore)
```

For an installed copy, use `find_package(mxplore REQUIRED)` in place of `add_subdirectory`.
Include `mxplore/mxplore.h` in your C or C++ code. If you need the [hardware models](models.md),
use a subdirectory build and also link `mxplore::models`.

## Build options

| CMake option | Default | Purpose |
|---|---|---|
| `MXPLORE_BUILD_TESTS` | On for standalone builds | Build tests |
| `MXPLORE_BUILD_EXAMPLES` | On for standalone builds | Build examples |
| `MXPLORE_BUILD_MODELS` | On | Build the hardware models |
| `MXPLORE_WITH_MPFR` | On | Enable the cross-check test if MPFR and GMP are available |
| `MXPLORE_WARNINGS_AS_ERRORS` | Off | Treat compiler warnings as errors |

## Examples

The `examples/` directory contains these programs:

| Example | What it shows |
|---|---|
| `quantize.c` | Quantize and dequantize a block |
| `dot_tiers.c` | Compare an exact dot product with different accumulation settings |
| `custom_formats.c` | Define custom element and scale formats |
| `accelerator_tile.cpp` | Compute a tile from packed operands in memory |
