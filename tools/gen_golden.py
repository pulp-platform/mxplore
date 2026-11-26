# Copyright 2026 ETH Zurich and University of Bologna
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# SPDX-License-Identifier: Apache-2.0
"""Golden vectors from ml_dtypes, gfloat and exact rationals."""

import random
import struct
import sys
import warnings
from fractions import Fraction
from pathlib import Path

import gfloat
import ml_dtypes
import numpy as np
from gfloat import formats as gf

CONV_TYPES = {
    "e4m3": (ml_dtypes.float8_e4m3fn, 8),
    "e5m2": (ml_dtypes.float8_e5m2, 8),
    "e3m2": (ml_dtypes.float6_e3m2fn, 6),
    "e2m3": (ml_dtypes.float6_e2m3fn, 6),
    "e2m1": (ml_dtypes.float4_e2m1fn, 4),
    "e8m0": (ml_dtypes.float8_e8m0fnu, 8),
    "e4m3fnuz": (ml_dtypes.float8_e4m3fnuz, 8),
    "e5m2fnuz": (ml_dtypes.float8_e5m2fnuz, 8),
}

BLOCK_TYPES = {
    "mxfp8_e5m2": gf.format_info_mxfp8_e5m2,
    "mxfp8_e4m3": gf.format_info_mxfp8_e4m3,
    "mxfp6_e3m2": gf.format_info_mxfp6_e3m2,
    "mxfp6_e2m3": gf.format_info_mxfp6_e2m3,
    "mxfp4_e2m1": gf.format_info_mxfp4_e2m1,
    "mxint8": gf.format_info_mxint8,
}


def f32_bits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


def round_binary32(q):
    """Round a Fraction to binary32 (round-to-nearest-even, overflow to infinity)."""
    if q == 0:
        return 0
    sign = 0x80000000 if q < 0 else 0
    a = abs(q)
    e = a.numerator.bit_length() - a.denominator.bit_length()
    if Fraction(2)**e > a:
        e -= 1
    e = max(e, -126)
    quantum = Fraction(2)**(e - 23)
    n, rem = divmod(a, quantum)
    n = int(n)
    if rem > quantum / 2 or (rem == quantum / 2 and n % 2 == 1):
        n += 1
    if n == 1 << 24:
        n >>= 1
        e += 1
    if e > 127:
        return sign | 0x7F800000
    if n < 1 << 23:
        return sign | n
    return sign | ((e + 127) << 23) | (n - (1 << 23))


def self_check(rng):
    for _ in range(200000):
        exp = rng.randint(-160, 140)
        d = rng.uniform(-2.0, 2.0) * 2.0**exp
        want = int(np.array([d], dtype = np.float64).astype(np.float32).view(np.uint32)[0])
        if round_binary32(Fraction(d)) != want:
            raise SystemExit(f"round_binary32 self-check failed for {d!r}")


def conv_inputs(dtype, width, rng):
    codes = np.arange(1 << width, dtype = np.uint8)
    vals = codes.view(dtype).astype(np.float64)
    finite = sorted({v for v in vals if np.isfinite(v)})
    xs = list(finite)
    for a, b in zip(finite, finite[1:]):
        xs += [a + (b - a) / 2, a + (b - a) / 4, a + 3 * (b - a) / 4]
    top = max(finite)
    xs += [top * 1.0625, top * 1.5, top * 4, float("inf"), float("-inf"), float("nan")]
    xs += [float(np.float32(rng.uniform(-2 * top, 2 * top))) for _ in range(300)]
    xs += [struct.unpack("<f", struct.pack("<I", rng.getrandbits(32)))[0] for _ in range(300)]
    out = []
    for x in xs + [-x for x in xs]:
        f = np.float32(x)
        if float(f) != x and np.isfinite(x):
            continue
        out.append(f)
    return out


def gen_conv(path, rng):
    lines = ["# fmt input_f32 expected_code  (ml_dtypes %s)" % ml_dtypes.__version__]
    for name, (dtype, width) in CONV_TYPES.items():
        for f in conv_inputs(dtype, width, rng):
            if name == "e8m0" and f == 0:
                continue
            if width < 8 and np.isnan(f):
                continue
            code = int(np.array([f], dtype = np.float32).astype(dtype).view(np.uint8)[0])
            lines.append("%s %08x %02x" % (name, f32_bits(f), code))
    path.write_text("\n".join(lines) + "\n")
    return len(lines) - 1


def random_block_values(rng, k):
    exp = rng.randint(-140, 120)
    vals = []
    for _ in range(k):
        r = rng.random()
        if r < 0.1:
            vals.append(0.0)
        elif r < 0.2:
            vals.append(rng.choice([-1, 1]) * 2.0**rng.randint(exp - 30, exp))
        else:
            vals.append(rng.uniform(-1, 1) * 2.0**(exp + rng.randint(-12, 0)))
    return [float(np.float32(v)) for v in vals]


def gen_blocks(path, rng):
    lines = ["# fmt k x_f32... ; scale ; elems...  (gfloat compute_scale_amax + encode_block)"]
    for name, fi in BLOCK_TYPES.items():
        for _ in range(60):
            vals = random_block_values(rng, fi.k)
            arr = np.array(vals, dtype = np.float64)
            scale = gfloat.compute_scale_amax(fi.etype.emax, arr)
            codes = list(gfloat.encode_block(fi, scale, arr / scale, gfloat.RoundMode.TiesToEven))
            xs = " ".join("%08x" % f32_bits(v) for v in vals)
            es = " ".join("%x" % c for c in codes[1:])
            lines.append("%s %d %s ; %x ; %s" % (name, fi.k, xs, codes[0], es))
    path.write_text("\n".join(lines) + "\n")
    return len(lines) - 1


def element_value(fi, code):
    return Fraction(gfloat.decode_float(fi, code).fval)


def gen_dots(path, rng):
    lines = ["# fmtA fmtB n ; a_scales ; a_elems ; b_scales ; b_elems ; expected_f32 (exact Fraction sum, RNE)"]
    names = list(BLOCK_TYPES)
    while len(lines) < 401:
        na, nb = rng.choice(names), rng.choice(names)
        fa, fb = BLOCK_TYPES[na], BLOCK_TYPES[nb]
        n = rng.choice([1, 5, 32, 33, 64, 100])
        wide = rng.random() < 0.5

        def operand(fi):
            blocks = (n + fi.k - 1) // fi.k
            lo, hi = (0, 254) if wide else (117, 137)
            scales = [rng.randint(lo, hi) for _ in range(blocks)]
            elems = []
            while len(elems) < n:
                c = rng.getrandbits(fi.etype.k)
                v = gfloat.decode_float(fi.etype, c).fval
                if np.isfinite(v):
                    elems.append(c)
            return scales, elems

        sa, ea = operand(fa)
        sb, eb = operand(fb)
        total = Fraction(0)
        for i in range(n):
            xa = Fraction(2)**(sa[i // fa.k] - 127) * element_value(fa.etype, ea[i])
            xb = Fraction(2)**(sb[i // fb.k] - 127) * element_value(fb.etype, eb[i])
            total += xa * xb
        if total == 0:
            continue
        fields = [" ".join("%x" % v for v in seq) for seq in (sa, ea, sb, eb)]
        lines.append("%s %s %d ; %s ; %08x" % (na, nb, n, " ; ".join(fields), round_binary32(total)))
    path.write_text("\n".join(lines) + "\n")
    return len(lines) - 1


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    out.mkdir(parents = True, exist_ok = True)
    warnings.simplefilter("ignore", RuntimeWarning)
    rng = random.Random(20261117)
    self_check(rng)
    print("conv:", gen_conv(out / "conv_ml_dtypes.txt", rng))
    print("blocks:", gen_blocks(out / "block_gfloat.txt", rng))
    print("dots:", gen_dots(out / "dot_fraction.txt", rng))


if __name__ == "__main__":
    main()
