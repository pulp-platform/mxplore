# API reference

Include `mxplore/mxplore.h` for the core API. Hardware models have separate headers.
Functions that can fail return `mxp_status`. To collect exception flags across calls, initialize
a `uint32_t` to zero and pass its address as `flags`. Pass `NULL` to skip collecting flags.

## Common definitions

```{doxygenfile} common.h
```

## Formats and conversions

```{doxygenfile} format.h
```

## Blocks and quantization

```{doxygenfile} block.h
```

## Dot products

```{doxygenfile} dot.h
```

## Hardware models

```{doxygenfile} mxdotp.h
```

```{doxygenfile} manta.h
```

```{doxygenfile} mxcore.h
```
