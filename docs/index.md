# MXplore Documentation

```{image} _static/mxplore-logo.png
:alt: MXplore
:width: 420px
```

MXplore is a C library for bit-accurate emulation of microscaling (MX) number formats and
arithmetic. It serves as a golden model for RTL verification, as the arithmetic engine of virtual
platforms such as GVSoC, and for numerical design-space exploration.

Every operation computes the exact result and rounds it once, with an explicitly specified
rounding. No host floating-point arithmetic is involved. Formats are fully configurable: the OCP
MX and OFP8 formats are presets, not limits.

MXplore is developed as part of the PULP project, a joint effort between ETH Zurich and the
University of Bologna.

```{toctree}
:maxdepth: 2
:caption: Contents

getting_started
concepts
models
validation
api
contributing
releasing
changelog
```
