<div align="center">
  <img src="docs/_static/mxplore-logo.png" alt="MXplore" width="420">
</div>

MXplore is a C library for bit-accurate emulation of microscaling (MX) number formats and
arithmetic. It serves as a golden model for RTL verification, as the arithmetic engine of virtual
platforms such as GVSoC, and for numerical design-space exploration.

MXplore is developed as part of the PULP project, a joint effort between ETH Zurich and the
University of Bologna.

## Features

- Any element format: floating-point layouts with any exponent and mantissa width, bias and
  special values, or integers with an implicit scale. The OCP MX and OFP8 formats are presets.
- Any scale format and block size, with OCP block quantization, packing and dequantization.
- Exact arithmetic with a single, explicitly specified rounding, in six rounding modes, with
  IEEE-style flags.
- Dot products as an exact reference, as a configurable datapath, and as bit-exact models of
  hardware validated against its RTL: cvfpu MXDOTP, MANTA and MXCore.

## Getting started

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build
```

```c
#include "mxplore/mxplore.h"

const mxp_block_format bf = mxp_bfmt_ocp_mxfp4_e2m1();  /* E2M1 elements, E8M0 scales, k = 32 */
const mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
float x[64];                                            /* ... fill ... */
uint8_t elems[32], scales[2];
mxp_quantize_f32(&bf, &cfg, x, 64, elems, sizeof elems, scales, sizeof scales, NULL);
```

More examples are in [examples/](examples/).

## Documentation

The documentation covers installation, the concepts, the hardware models, validation and the API
reference. Build it locally with Sphinx; the API reference also needs doxygen:

```sh
pip install -r requirements-dev.txt
sphinx-build docs docs/_build
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

MXplore is released under the Apache License 2.0; see [LICENSE](LICENSE).
