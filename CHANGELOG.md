# Changelog

## 0.1.0 (2026-11-25)

Initial release.

- Configurable floating-point and integer formats with OCP MX, OFP8, FNUZ, and IEEE presets.
- Single-rounding conversions with six rounding modes and IEEE-style exception flags.
- Configurable MX block quantization, packing, and dequantization.
- Exact dot products and a configurable datapath with optional group rounding.
- Bit-accurate models of cvfpu MXDOTP, MANTA (MXINT8), and MXCore, with RTL regression vectors.
- CMake integration, C and C++ examples, and a generated C API reference.
