# API Reference

The library API is declared in `mxplore/mxplore.h`, which includes the headers below. Every
function that can fail returns an `mxp_status`, and operations that round OR their exception
flags into an optional `flags` word.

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
