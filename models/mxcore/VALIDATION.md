# MXCore model: validation

[mxcore.h](mxcore.h) computes MXCore's results as its RTL does:
- `mxp_mxcore_dotp` is one MXDOTP operation of a processing element;
- `mxp_mxcore_quantize` is the MXFP8 and MXFP4 output stage, for one block of 32 results;
- `mxp_mxcore_to_bf16` is the BF16 output stage.

## Hardware revision

- **RTL:** [pulp-platform/MXCore](https://github.com/pulp-platform/MXCore), branch `gwaihir`,
  commit `955ba9d`. Its `Bender.lock` pins cvfpu at `e49def0`, common_cells at `63b7c50` and
  hwpe-stream at `24ce836`. The testbenches use the same revisions.
- **Dot product:** cvfpu's `fpnew_mxdotp_multi_opt`, as `mxcore_pe` instantiates it: 256-bit
  operands, the scales as `{scale_b, scale_a}`, and the accumulator from the PE's output buffer.
- **Output stage:** `mxcore_hwpe_block_quantizer` with `Saturate` = 1 and `BlockSize` = 32, as
  `mxcore_hwpe_top` instantiates it.

## Semantics

**Dot product.** One operation computes `acc + 2^(sa + sb - 254) * sum(a[i] * b[i])` over 32
FP8 element pairs (E5M2 or E4M3) or 64 FP4 pairs (E2M1), with an FP32 accumulator and result.
The rounding mode is any of the six that `REG_CTRL_ENGINE[2:0]` selects. A longer dot product is
a chain of operations, each taking the previous result as its accumulator, as the PE does through
its output buffer.

The algorithm is the one of the cvfpu MXDOTP model ([models/mxdotp](../mxdotp/VALIDATION.md#semantics)),
with the same element formats, special-input rules, accumulator shortcut and signed zeros. Two
things differ:
- The product window is 97 bits wide instead of 95, so the accumulator is returned unchanged
  when `shift > 72` (70 in MXDOTP). The lower bound stays at −24.
- The unit has no status output, so the model returns no flags.

The hardware packs two FP4 elements per byte. The model takes one code per element and pairs
`a[i]` with `b[i]`; the testbench puts element `2j` in the low nibble of byte `j`.

**MXFP8 and MXFP4 output.** The element formats E5M2, E4M3 and E2M1 have the largest exponents
`emax` = 15, 8 and 2. For a block of 32 FP32 values:
- The scale byte is `max(e_max - emax, 0)`, where `e_max` is the largest FP32 exponent field in
  the block (255 if the block holds an Inf or NaN). For a block whose largest value is normal,
  this is OCP's scale. The byte never overflows, and it stops at 2^-127.
- Each element is the value divided by `2^(scale - 127)`, rounded to nearest-even and saturated
  to the largest finite element (±57,344, ±448, ±6), apart from the two differences below.
  Infinities saturate in the same way. A NaN becomes 0x7D (E5M2) or 0x7F (E4M3) with its sign,
  or ±0 in E2M1. A zero keeps its sign.
- With poisoning enabled (`REG_CTRL_ENGINE[25]`), a block that holds an Inf or NaN is replaced:
  every MXFP8 element becomes the positive NaN code (0x7D, 0x7F), and every MXFP4 element becomes
  0 with the scale 0xFF (NaN). The RTL also poisons a scale overflow, which FP32 inputs cannot
  reach.

**BF16 output.** Each value is rounded to nearest-even, `(x + 0x7FFF + bit 16) >> 16`. A finite
value that rounds past the largest BF16 value becomes infinity, an infinity stays one, and a NaN
becomes 0x7FC0 with its sign.

## Differences from exact OCP conversion

Both come from the RTL, and the model reproduces them:

1. **Sticky bit of subnormal elements.** When an element falls in the element format's subnormal
   range, the quantizer shifts the FP32 significand right and drops the shifted-out bits before
   it computes the sticky bit. A value just above a halfway point then rounds like a tie, to
   even. For example, with E5M2, scale 0xF0 and x = 0x70A00001 (1.25·2^98 plus one FP32 ulp),
   the RTL gives 0x02 and exact rounding gives 0x03.
2. **FP32 subnormal inputs.** The quantizer does not normalize them. When one falls in the
   element format's normal range, it is converted as 2^-126 + |x|, without carrying a round-up
   into the exponent. This needs a block whose largest value is below 2^-96 (E5M2), 2^-111
   (E4M3) or 2^-123 (E2M1). For example, with E4M3, scale 0x00 and x = 0x0006A4F2 (about
   6.1·10^-40), the RTL gives 0x40 (2^-126) and exact rounding gives 0x1D (about 6.0·10^-40).

The quantizer testbench also compares every RTL element with MXplore's exact conversion
(`mxp_encode`, nearest-even with saturation, at the RTL's scale). In the 1,000,000-block run
below, 73,947 of 22.5 million finite elements in blocks without poisoning differ: 60,842 with an
FP32 subnormal input and 13,105 others. A one-off check on 63 million random elements traced
every difference to exactly one of the two causes. Fixing the sticky bit alone or normalizing
alone makes it exact, and with both fixes every element equals exact rounding.

## Testbenches

`rtl/` holds two Questa testbenches. In both, a C++ driver loaded through DPI-C generates the
inputs and checks every output against the model.

- `tb_top.sv`, `tb_questa.sv` and `tb.cpp` drive `fpnew_mxdotp_multi_opt`. `rtl/run.sh` clones
  cvfpu and common_cells.
- `tb_quant.sv` and `quant.cpp` drive `mxcore_hwpe_block_quantizer` through its hwpe-stream
  interfaces, with their protocol assertions enabled. `rtl/run_quant.sh` clones MXCore, cvfpu and
  hwpe-stream.

```sh
models/mxcore/rtl/run.sh <seed> <operations> [mismatches to print]
# environment: DIRECTED=<% directed operations>, STALL=<% output stalls>, DUMP=<file>, DUMPN=<count>, QUESTA
models/mxcore/rtl/run_quant.sh <seed> <blocks> [differences to print]
# environment: DUMP=<file>, DUMPN=<count>, QUESTA
```

The dot-product generator is the one of [models/mxdotp](../mxdotp/VALIDATION.md#testbench),
adapted to 32 and 64 elements and the bound of 72. It covers:
- the three source formats × six rounding modes;
- random and special element codes, sparse and exactly cancelling vectors, scales over the whole
  range, and accumulators near, far from, cancelling and at zero;
- random output back-pressure;
- directed cases:
  - NaN scales;
  - single exact products for ties and exact cancellation;
  - results near the smallest normal;
  - shifts within two bits of both shortcut bounds;
  - overflow.

The quantizer generator covers:
- the three element formats, with poisoning enabled on a quarter of the blocks;
- blocks centred anywhere in the FP32 range, including tiny blocks and blocks near the top;
- zeros, FP32 subnormals, rare infinities and NaNs, and significands with one high bit and the
  lowest bit set, which land just above a tie.

The BF16 output is checked on every value of every block.

**Simulator.** The runs use Questa 2023.4. Unlike cvfpu `pulp`, this unit compares the scale
with the unsigned literal `8'hff`, so the Verilator issue of
[models/mxdotp](../mxdotp/VALIDATION.md#testbench) does not affect its NaN scales. Verilator was
not tried.

## Results (2026-11-24)

**Dot product.** Ten runs of 1,000,000 operations each:
- seeds 101–105 with 20% directed operations and no output stalls;
- seeds 201–205 with 40% directed operations and 25% output stalls.

| Operations | Result mismatches |
|---|---|
| 10,000,000 | 0 |

Coverage, summed over the ten runs:

| Category | Operations |
|---|---|
| per source format, per rounding mode | 3.33M, 1.67M each |
| regular path | 7,160,728 |
| shortcut, accumulator above the window | 1,309,906 |
| shortcut, zero sum with the accumulator below the window | 551,332 |
| special inputs (of which NaN scales) | 978,034 (604,558) |
| shift within two bits of the upper, lower bound | 236,445, 224,411 |
| results: subnormal, +0, −0 | 339,777, 294,558, 83,168 |
| results: infinity, NaN | 283,204, 955,693 |

**Output stage.** Five runs of 200,000 blocks, seeds 1–5:

| Blocks (E5M2, E4M3, E2M1) | Poisoned blocks | Scale, element and BF16 mismatches |
|---|---|---|
| 1,000,000 (332,717, 333,092, 334,191) | 83,115 | 0 |

**Golden model.** The 51 PyGolden vectors in `tests/data/dot_mxcore_pygolden.txt` with MXCore's
configuration (VS 32, E5M2, E4M3 or E2M1, FP32 accumulator) are reproduced exactly by chaining
`mxp_mxcore_dotp`.

## Regression

`tests/data/mxcore_rtl.txt` holds RTL results with their inputs:
- 2,000 dot-product operations from seed 300, with 60% directed operations and 10% output
  stalls;
- 300 output blocks from seed 300, with their scale, elements and BF16 values.

`test_mxcore` checks the model against these vectors and the 51 PyGolden vectors, so no simulator
is needed.

## Not covered

- The rest of the accelerator: data movement, tiling, the output buffer and its bias preload,
  register programming and timing. No accelerator-level testbench was run.
- Other parameters: a `VectorSize` other than 32, and `Saturate` = 0.
- The dot-product unit's status flags, which MXCore does not expose.
- INT8 and FP6 sources, and BF16 accumulation, which MXCore's configuration does not enable.
