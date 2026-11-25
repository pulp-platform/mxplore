# Format descriptors

An `mxp_format` describes **only** what each code of an element or scale format means. Rounding,
saturation and accumulation are separate policies (see [numerics.md](numerics.md)). A descriptor
is accepted by `mxp_format_check` only if its semantics are fully defined below. Anything else is
rejected with `MXP_ERR_INVALID` (inconsistent fields) or `MXP_ERR_UNSUPPORTED` (outside the
documented limits).

## Floating-point formats (`kind = MXP_KIND_FLOAT`)

Code layout, MSB to LSB: `[sign: has_sign bits][exponent field: exp_bits][mantissa field: man_bits]`.
A code is decoded by the first rule that applies:

| # | Condition | Value |
|---|---|---|
| 1 | `specials = IEEE`, exponent field all ones | mantissa 0: ±Inf; otherwise NaN |
| 2 | `specials = FN`, exponent and mantissa fields all ones | NaN (both signs) |
| 3 | `specials = FNUZ`, sign 1 and all other bits 0 | NaN (the only NaN; there is no −0) |
| 4 | `subnormals = 1`, exponent field 0 | `(−1)^s · 0.m · 2^(1−bias)` (±0 when the mantissa is 0) |
| 5 | otherwise | `(−1)^s · 1.m · 2^(e−bias)` |

With `subnormals = 0`, exponent field 0 is an ordinary normal binade and **the format has no zero**
(E8M0). `specials = NONE` means that every code is a finite number (FP6, FP4).

Derived quantities:

- precision `p = man_bits + 1`;
- smallest normal exponent `emin = (subnormals ? 1 : 0) − bias`;
- `emax`, the exponent of the leading bit of the largest finite value.

All of them are reported by `mxp_format_get_props`.

Limits:

- `1 ≤ exp_bits ≤ 11`, `man_bits ≤ 52`, total width ≤ 64, `|bias| ≤ 4096`.
- Every value must be exactly representable in binary64.
- `IEEE` requires `man_bits ≥ 1`.
- `FNUZ` requires a sign bit and `subnormals = 1`.
- At least one positive finite value must exist.
- The integer-only fields must be 0.

## Integer formats (`kind = MXP_KIND_INT`)

Width is `has_sign + man_bits` (1 to 32 bits; at least 2 when signed). The value is
`integer · 2^int_lsb_exp`.

| Encoding | Range | Notes |
|---|---|---|
| two's complement (`has_sign = 1`, `MXP_INT_TWOS_COMPLEMENT`) | `[−2^(w−1), 2^(w−1)−1]` | no −0 |
| sign-magnitude (`has_sign = 1`, `MXP_INT_SIGN_MAGNITUDE`) | `±(2^(w−1)−1)` | has −0 |
| unsigned (`has_sign = 0`) | `[0, 2^w − 1]` | |

`int_symmetric = 1` (two's complement only) excludes the most negative code from **encoding**:
conversions saturate to `−(2^(w−1)−1)`. Decoding still maps that code to `−2^(w−1)`, because a
datapath that receives it would multiply it as an ordinary integer. OCP INT8 is symmetric in its
Table 6, and the spec notes that −2 "may be left unused" [OCP MX v1.0 §5.3.4].

Limits: `int_lsb_exp ∈ [−1074, 990]`. The floating-point-only fields must be 0.

## Presets

| Function | Encoding | Max | Min normal | Min positive | Specials |
|---|---|---|---|---|---|
| `mxp_fmt_binary64/32/16()` | IEEE 754 | — | — | — | IEEE |
| `mxp_fmt_bfloat16()` | E8M7, bias 127 | ≈3.39e38 | 2^-126 | 2^-133 | IEEE |
| `mxp_fmt_ocp_e5m2()` | E5M2, bias 15 | 57344 | 2^-14 | 2^-16 | IEEE: Inf `0x7C`, NaN `0x7D–0x7F` |
| `mxp_fmt_ocp_e4m3()` | E4M3, bias 7 | 448 | 2^-6 | 2^-9 | FN: NaN `0x7F`/`0xFF` |
| `mxp_fmt_ocp_e3m2()` | E3M2, bias 3 | 28 | 0.25 | 0.0625 | none |
| `mxp_fmt_ocp_e2m3()` | E2M3, bias 1 | 7.5 | 1 | 0.125 | none |
| `mxp_fmt_ocp_e2m1()` | E2M1, bias 1 | 6 | 1 | 0.5 | none |
| `mxp_fmt_ocp_e8m0()` | unsigned E8M0, bias 127, no subnormals | 2^127 | 2^-127 | 2^-127 | FN: NaN `0xFF`, no zero |
| `mxp_fmt_ocp_int8()` | 8-bit two's complement, LSB 2^-6, symmetric | 127/64 | — | 1/64 | none |
| `mxp_fmt_e4m3fnuz()` | E4M3, bias 8 | 240 | 2^-7 | 2^-10 | FNUZ: NaN `0x80` |
| `mxp_fmt_e5m2fnuz()` | E5M2, bias 16 | 57344 | 2^-15 | 2^-17 | FNUZ: NaN `0x80` |

The OCP values are checked against Tables 2, 4, 5, 6 and 7 of the OCP MX v1.0 and OFP8
specifications in `tests/test_format.cpp`.

Block presets (`mxp_bfmt_ocp_*`) combine these element formats with E8M0 scales and k = 32, per
OCP MX v1.0 Table 1. Formats used inside blocks must be at most 32 bits wide, with at most 24
significand bits.

## Codes produced by encoding

- **NaN.** IEEE formats produce the positive quiet NaN: exponent all ones, mantissa MSB set
  (binary32 `0x7FC00000`, E5M2 `0x7E`). FN formats produce the positive all-ones code (E4M3
  `0x7F`, E8M0 `0xFF`). FNUZ formats produce `0x80`. A format without NaN receives code 0 and
  the `MXP_FLAG_INVALID` flag.
- **Zero.** The sign of a zero result follows the exact value when the format has −0. Otherwise
  the result is +0.

## Not expressible yet

- **Exponent-only scales with a two's-complement exponent byte**, such as MXCore's first output
  quantizer (`edf45a6`; E8M0 since `b585dca`).
- **P3109-style formats** with both a NaN at `0x80` and Inf at the maximum codes.
- **Formats with a zero code but no subnormals.** Hardware flush-to-zero belongs to the arithmetic
  policy instead.
- **Multi-level scaling.** Examples are a per-tensor FP32 scale on top of block scales, or shared
  micro-exponents (MX9/MX6/MX4 in Rouhani et al., ISCA 2023). The outer levels can be applied by
  the caller today; a native descriptor is future work.
