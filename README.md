<div align="center">
  <img src="docs/_static/mxplore-logo.png" alt="MXplore" width="420">
</div>

MXplore is a C library for bit-accurate microscaling (MX) arithmetic. Use it to experiment with
number formats, run arithmetic in a simulator such as GVSoC, or check accelerator outputs against
a software reference.

MXplore is developed as part of the PULP project, a joint effort between ETH Zurich and the
University of Bologna.

## Features

- Presets for OCP MX and OFP8, plus custom floating-point and integer formats.
- Block quantization, packing, and dequantization with configurable shared scales and block sizes.
- Six rounding modes and IEEE-style exception flags.
- Exact and configurable dot products, plus bit-accurate models of cvfpu MXDOTP, MANTA, and MXCore.

## Getting started

```sh
cmake -S . -B build
cmake --build build -j
(cd build && ctest --output-on-failure)
./build/examples/quantize
```

See the [quickstart](docs/getting_started.md) for requirements and CMake integration, or browse the
[examples](examples/).

## Documentation

Browse the [documentation](https://pulp-platform.github.io/mxplore/) for format and arithmetic
behavior, supported hardware configurations, and the C API reference. Its version menu switches
between `main`, `devel`, and each release. To build the HTML locally, install Doxygen and use
Python 3.11 or newer:

```sh
python3.11 -m venv .venv
.venv/bin/python -m pip install -r requirements-dev.txt
.venv/bin/sphinx-build docs docs/_build
```

Open `docs/_build/index.html` to read the docs and the generated C API reference.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

MXplore is licensed under the [Apache License 2.0](LICENSE).
