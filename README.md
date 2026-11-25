# MXplore

Bit-accurate emulation of microscaling (MX) number formats and arithmetic, for golden models, RTL
verification, virtual platforms (GVSoC) and numerical design-space exploration.

MXplore models MXINT and MXFloat with fully configurable formats. Elements can be any
floating-point layout (exponent/mantissa width, bias, IEEE/FN/FNUZ/finite-only specials,
subnormals on or off) or any two's-complement, sign-magnitude or unsigned integer with an implicit
scale. Scales can be E8M0 or any other format, including non-powers of two. Block sizes are
arbitrary. The OCP MX v1.0/v1.1 and OFP8 formats are presets, not limits.

All arithmetic is exact integer arithmetic with a single, explicitly specified rounding step. No
host floating-point rounding, environment or excess precision is involved.

## Three tiers, never conflated

| Tier | Function | Meaning |
|---|---|---|
| 1. Mathematical reference | `mxp_dot_exact` | exact sum, rounded once to the output format |
| 2. Configurable arithmetic | `mxp_dot_datapath` | parameterized datapath: fused groups into an accumulator format, optionally rounded into a group format first, with denormals-are-zero and an always-+0 option |
| 3. Hardware model | `models/` | a model of one accelerator, validated against its RTL: cvfpu MXDOTP, MANTA |

The OCP specification leaves dot-product precision and order implementation-defined. Tier 1 is
therefore a reference, not a claim about any hardware. See [docs/design.md](docs/design.md).

## Quick start

```sh
cmake -S . -B build && cmake --build build -j && ctest --test-dir build
```

```c
#include "mxplore/mxplore.h"

const mxp_block_format bf = mxp_bfmt_ocp_mxfp4_e2m1();   /* E2M1 elements, E8M0 scale, k=32 */
const mxp_quant_cfg cfg = mxp_quant_cfg_ocp();          /* OCP §6.3 floor rule, RNE + clamp */
float x[64];                                             /* ... fill ... */
uint8_t elems[32], scales[2];
uint32_t flags = 0;
mxp_quantize_f32(&bf, &cfg, x, 64, elems, sizeof elems, scales, sizeof scales, &flags);

const mxp_mx_operand a = {&bf, elems, scales};
const mxp_format f32 = mxp_fmt_binary32();
uint64_t c;                                              /* binary32 bit pattern */
mxp_dot_exact(&a, &a, 64, NULL, 0, &f32, mxp_rounding_ieee(), &c, &flags);
```

The library builds as a static or shared library with a C99 API. Use it from CMake with
`find_package(mxplore)` or `add_subdirectory`. MPFR is an optional test-only dependency. See
`examples/` for C and C++ programs, including a simulator-style tile computation on encoded
operands held in memory.

## Status (v0.1.0)

- **Implemented:**
  - format descriptors with exact decode/encode, 6 rounding modes, 3 overflow policies,
    flush-to-zero, an always-+0 option and IEEE-style flags;
  - OCP presets for every MX element format, E8M0, FNUZ FP8 and IEEE formats;
  - packing;
  - block quantization with the OCP v1.0, v1.1 `expAdj`, no-clip and nearest scale rules;
  - dequantization;
  - the tier-1 exact dot product and the tier-2 datapath, including per-group rounding and
    denormals-are-zero;
  - hardware models of cvfpu MXDOTP ([models/mxdotp](models/mxdotp/VALIDATION.md)), the MANTA MXINT8
    accelerator ([models/manta](models/manta/VALIDATION.md)) and the MXCore accelerator
    ([models/mxcore](models/mxcore/VALIDATION.md)).
- **Verified:**
  - 94M exhaustive oracle checks over 900 formats;
  - host FPU and `_Float16` cross-checks;
  - MPFR cross-checks;
  - golden vectors from ml_dtypes, gfloat and exact rationals;
  - tier 2 reproduces the MXCore Python golden model (PyGolden), except for one zero-sign case;
  - the MXDOTP, MANTA and MXCore models match RTL simulation in every result (MXDOTP also in every
    flag);
  - sanitizer-clean on GCC 8/14 and Clang 17.

  See [docs/validation.md](docs/validation.md).
- **Not yet:**
  - more hardware models;
  - alignment, truncation and fixed-point accumulator parameters;
  - a GVSoC component;
  - a C++ convenience layer.

  See the roadmap in [docs/design.md](docs/design.md#8-roadmap-and-validation-milestones).

## Documentation

- [docs/design.md](docs/design.md): Phase 1 assessment of existing libraries and hardware,
  emulation strategy, architecture, roadmap
- [docs/formats.md](docs/formats.md): exact format descriptor semantics, presets, limits
- [docs/numerics.md](docs/numerics.md): rounding, overflow, special values, scale rules, dot
  semantics
- [docs/validation.md](docs/validation.md): oracles, results, RTL vector format
- [models/](models/README.md): hardware models and their validation

## Licence

Apache-2.0, see [LICENSE](LICENSE).
