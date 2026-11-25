# Changelog

This file contains the changelog for the MXplore project. It is divided into sections by version.
Each section lists the pull requests of that version and what was added, changed, fixed and
removed.

## Unreleased (Planned Release Target: v0.1.0)

### Added
- Format descriptors for any floating-point or integer element and scale format, with presets for the OCP MX, OFP8, FNUZ and IEEE formats
- Single-rounding conversions in six rounding modes, with three overflow policies, flush-to-zero, an always-+0 option and IEEE-style flags
- Block quantization with the OCP v1.0, MX v1.1 `expAdj`, no-clip and nearest scale rules, packing and dequantization
- The tier-1 exact dot product and the configurable tier-2 datapath with fused groups, group rounding and denormals-are-zero
- Hardware models validated against RTL simulation: cvfpu MXDOTP, MANTA (MXINT8) and MXCore
- Tests against independent oracles and RTL vectors
- Sphinx documentation with a generated API reference
- pre-commit formatting and license checks, and GitHub Actions workflows for tests, linting and documentation
