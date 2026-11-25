# cvfpu MXDOTP

`mxp_mxdotp` (`models/mxdotp/mxdotp.h`) computes one MXDOTP operation of the cvfpu FPU as the RTL
does, including its status flags.

## Hardware revision

- **RTL:** [pulp-platform/cvfpu](https://github.com/pulp-platform/cvfpu), branch `pulp`, commit
  `35cb37e`, module `fpnew_mxdotp_multi_wrapper`.
- **Configuration**, as `fpnew_opgroup_multifmt_slice` instantiates it:
  - 64-bit lane, `VectorSize` 8, FP6 unroll 8, four pipeline registers;
  - sources FP8 (E5M2), FP8ALT (E4M3), FP6 (E3M2), FP6ALT (E2M3), FP4 (E2M1) and INT8;
  - destinations FP32 and BF16 (FP16ALT).

## Semantics

One operation computes `acc + 2^(sa + sb - 254) * sum(a[i] * b[i])` over n elements:
- 8 for FP8, FP8ALT and INT8;
- 16 for FP4;
- FP6 and FP6ALT spread a 32-element block over three operations, with elements 0–9, 10–20 and
  21–31.

**Element formats:**
- E5M2 has IEEE infinities and NaNs.
- E4M3 follows OCP: no infinity, NaN only at S.1111.111, maximum 448.
- E3M2, E2M3 and E2M1 have no special values.
- INT8 is two's complement at weight 1, including −128.
- Scales are E8M0, with 0xFF meaning NaN.

The model follows the three paths of the RTL:

1. **Special inputs:** a NaN or infinite element, a 0xFF scale, or a NaN or infinite
   accumulator. The rules apply in this order:
   - 0·∞ gives NaN and invalid;
   - otherwise, any NaN gives NaN, and invalid only if an element or the accumulator is a
     signalling NaN;
   - otherwise, +∞ together with −∞ gives NaN and invalid;
   - otherwise the result is ±∞.

   NaN results are the canonical quiet NaN. No other flag is raised.
2. **Shortcut:** let E be the accumulator's exponent field, plus 1 for a subnormal, or 0 for zero.
   Then `shift = E - sa - sb + 138` is the position of the accumulator's LSB relative to the LSB
   of the 95-bit product window.
   - If `shift > 70`, the result is the accumulator, with inexact raised if the product sum is
     nonzero.
   - If `shift < -24` and the product sum is exactly zero, the result is the accumulator with no
     flags.
3. **Regular path:** the exact sum, rounded once. This is tier 2 with `group` = n, in any of the
   six rounding modes.
   - An exact zero is +0. An inexact zero keeps the sign of the exact sum.
   - Underflow is raised only when the result is inexact and the delivered result is subnormal or
     zero.

## Differences from a correctly rounded dot product

The model reproduces all of these:

1. **Directed rounding in the shortcut.** When `shift > 70`, RTZ, RDN, RUP and ROD results can be
   one ulp off. A ±0 accumulator stays ±0 instead of becoming the smallest subnormal.
2. **Signed zero.** An exact zero is +0 even when rounding down (IEEE: −0). A −0 accumulator plus a
   zero product sum stays −0 on both shortcut paths (IEEE: +0 under RNE).
3. **Underflow.** The flag is decided on the delivered result, which is neither IEEE's
   before-rounding nor its after-rounding rule. The shortcut never raises it.
4. **Invalid.** It is not raised for +∞ + −∞ when a quiet NaN is also present. IEEE leaves this
   case implementation-defined.

## Testbench

`models/mxdotp/rtl/` holds a SystemVerilog top (`tb_top.sv`, `tb_questa.sv`) and a C++ driver (`tb.cpp`),
loaded through DPI-C. The driver generates the operations, packs the operands and compares every
result and all five status flags with `mxp_mxdotp`.

`models/mxdotp/rtl/run.sh` clones cvfpu at `35cb37e`, builds MXplore and the driver, compiles the RTL and runs
Questa:

```sh
models/mxdotp/rtl/run.sh <seed> <operations> [mismatches to print]
# environment: DIRECTED=<% directed operations>, STALL=<% output stalls>, QUESTA=<sepp wrapper or empty>
```

The generator covers:

- all source formats × both destinations × all six rounding modes;
- random and special element codes, scales over the whole range, and accumulators near, far
  from, cancelling and at zero;
- eight interleaved FP6 streams, with other formats interleaved between them;
- random output back-pressure;
- directed cases:
  - NaN scales;
  - single exact products for ties and exact cancellation;
  - results near the smallest normal;
  - shifts within two bits of both shortcut bounds;
  - overflow.

**Simulator.** Use Questa, not Verilator.
- Verilator 5.020 treats an element of a signed packed array as signed (checked with a
  five-line test); IEEE 1800 §7.4.1 and Questa make it unsigned.
- The scale classifier relies on the standard rule (`operands_c_in[i] == 2**SCALE_WIDTH-1`), so
  under Verilator a 0xFF scale acts as 2^-128 instead of NaN.
- On the same 200,000 operations, that was the only difference between the two simulators.

## Results (2026-11-20)

Ten runs of 1,000,000 operations each, in Questa 2023.4:
- seeds 101–105 with 20% directed operations and no output stalls;
- seeds 201–205 with 40% directed operations and 25% output stalls.

| Operations | Result mismatches | Flag mismatches | BF16 NaN-box errors |
|---|---|---|---|
| 10,000,000 | 0 | 0 | 0 |

The model's last change only moved the shortcut test ahead of the regular path. Seed 301
(1,000,000 operations, 30% directed, 10% output stalls) checked the final code: 0 mismatches.

Coverage, summed over the ten runs:

| Category | Operations |
|---|---|
| per source format | 1.59M to 1.70M each |
| per destination, per rounding mode | 5.0M, 1.67M each |
| regular path | 7,375,500 |
| shortcut, accumulator above the window | 1,390,883 |
| shortcut, zero sum with the accumulator below the window | 547,097 |
| special inputs (of which NaN scales) | 686,520 (603,306) |
| shift within two bits of the upper, lower bound | 243,412, 228,377 |
| results: subnormal, smallest normal, +0, −0 | 337,823, 1,809, 280,408, 85,588 |
| results: infinity, NaN | 246,437, 674,654 |
| flags: inexact, underflow, overflow, invalid | 6,086,333, 167,604, 468,954, 23,543 |

Each rule under [Semantics](#semantics) comes from a mismatch, not from an assumption. The same
testbench was first run against plain tier 2: correct rounding, +0 for every zero, IEEE flags. On
200,000 operations it found:
- 9,150 shortcut results in the directed modes;
- 1,310 results that differ only in the sign of a zero;
- 576 differences in flags only.

## Regression

`tests/data/mxdotp_rtl.txt` holds 4,000 vectors with their RTL results and flags, from seed 300
with 60% directed operations and 10% output stalls. `test_mxdotp` checks the model against them,
so no simulator is needed.

## Not covered

- Other cvfpu configurations (lane width, vector size, FP6 unroll).
- The full `fpnew_top`: operand NaN-boxing checks and operation decoding.
- The `feature/mxdotp` branch (`d9855a0`).
- Stochastic rounding, which this configuration does not build.
