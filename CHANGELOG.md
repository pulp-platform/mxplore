# Changelog

## Unreleased (Planned Release Target: v0.1.0)

### Added
- Format descriptors for any floating-point or integer element and scale format, with presets for the OCP MX, OFP8, FNUZ and IEEE formats
- Single-rounding conversions in six rounding modes, with three overflow policies, flush-to-zero, an always-+0 option and IEEE-style flags
- Block quantization with the OCP v1.0, MX v1.1 `expAdj`, no-clip and nearest scale rules, packing and dequantization
- Exact dot products and a configurable datapath with fused product groups, group rounding, and denormals-are-zero
- Hardware models validated against RTL simulation: cvfpu MXDOTP, MANTA (MXINT8) and MXCore
- Tests against independent oracles and RTL vectors
- Sphinx documentation with a generated API reference
- pre-commit formatting and license checks, and GitHub Actions workflows for tests, linting and documentation

### Changed
- Shorten the documentation and make the quickstart, arithmetic options, and hardware model scope easier to find

### Removed
- Validation page and dated test results from the hardware model guides
