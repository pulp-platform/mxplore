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
"""Dot-product vectors from the MXCore Python golden model (PyGolden)."""

import argparse
import collections
import contextlib
import importlib.util
import io
import math
import random
import struct
import sys
from fractions import Fraction
from pathlib import Path

Elem = collections.namedtuple("Elem", "name width exp man bias")
ELEMS = {
    "FP8": Elem("e5m2", 8, 5, 2, 15),
    "FP8ALT": Elem("e4m3", 8, 4, 3, 7),
    "FP6": Elem("e3m2", 6, 3, 2, 3),
    "FP6ALT": Elem("e2m3", 6, 2, 3, 1),
    "FP4": Elem("e2m1", 4, 2, 1, 1),
    "INT8": Elem("int8", 8, 0, 0, 0),
}
ACCS = {"FP32": ("binary32", 23), "BF16": ("bfloat16", 7)}
MODES = ("wide", "near", "sparse", "cancel", "extreme", "tie", "special", "subnormal")


def width(dtype):
    return ELEMS[dtype].width


def fields(dtype, code):
    e, m = ELEMS[dtype].exp, ELEMS[dtype].man
    return code >> (e + m), (code >> m) & ((1 << e) - 1), code & ((1 << m) - 1)


def fp9_binary(dtype, code):
    if dtype == "INT8":
        return f"{code:08b}"
    sign, exp, man = fields(dtype, code)
    return f"{sign}{exp:05b}{man << (3 - ELEMS[dtype].man):03b}"


def is_special(dtype, code):
    if dtype not in ("FP8", "FP8ALT"):
        return False
    _, exp, man = fields(dtype, code)
    return (dtype == "FP8" and exp == 31) or (dtype == "FP8ALT" and exp == 15 and man == 7)


def elem_value(dtype, code):
    if dtype == "INT8":
        return Fraction(code - 256 if code & 0x80 else code)
    m, bias = ELEMS[dtype].man, ELEMS[dtype].bias
    sign, exp, man = fields(dtype, code)
    if exp == 0:
        mag = Fraction(man, 1 << m) * Fraction(2)**(1 - bias)
    else:
        mag = (1 + Fraction(man, 1 << m)) * Fraction(2)**(exp - bias)
    return -mag if sign else mag


def negate(dtype, code):
    if dtype == "INT8":
        return None if code == 0x80 else (-code) & 0xFF
    return code ^ (1 << (width(dtype) - 1))


def acc_float(acc, bits):
    f32 = bits if acc == "FP32" else bits << 16
    return struct.unpack(">f", struct.pack(">I", f32))[0]


def finite_code(rng, dtype):
    while True:
        c = rng.getrandbits(width(dtype))
        if not is_special(dtype, c):
            return c


def element(rng, dtype, mode):
    if mode == "special" and dtype in ("FP8", "FP8ALT") and rng.random() < 0.03:
        while True:
            c = rng.getrandbits(8)
            if is_special(dtype, c):
                return c
    if mode in ("sparse", "tie") and rng.random() < 0.75:
        return 0 if dtype == "INT8" else rng.getrandbits(1) << (width(dtype) - 1)
    return finite_code(rng, dtype)


def scale_code(rng, mode, part):
    if mode == "wide":
        return rng.randint(0, 254)
    if mode == "special" and rng.random() < 0.03:
        return 255
    return min(254, max(0, 127 + part + rng.randint(-4, 4)))


def exponent_of(q):
    a = abs(q)
    e = a.numerator.bit_length() - a.denominator.bit_length()
    return e - 1 if Fraction(2)**e > a else e


def lowest_bit(q):
    num, den = abs(q.numerator), q.denominator
    return (num & -num).bit_length() - 1 - (den.bit_length() - 1)


def acc_with_exponent(rng, acc, e):
    _, man = ACCS[acc]
    if e < -126 or e > 127:
        return None
    return (rng.getrandbits(1) << (8 + man)) | ((e + 127) << man) | rng.getrandbits(man)


def truncated_negation(acc, q):
    _, man = ACCS[acc]
    e = exponent_of(q)
    if e < -126 or e > 127:
        return None
    sig = int(abs(q) / Fraction(2)**(e - man))
    return (int(q > 0) << (8 + man)) | ((e + 127) << man) | (sig - (1 << man))


def random_acc(rng, acc):
    return rng.getrandbits(32 if acc == "FP32" else 16)


def preload(rng, acc, mode, exact):
    _, man = ACCS[acc]
    if mode == "tie" and exact != 0:
        t = lowest_bit(exact) + 1
        bits = acc_with_exponent(rng, acc, t + man)
        if bits is not None:
            return bits | ((1 << man) - 1) if rng.random() < 0.3 else bits
    if mode == "cancel" and exact != 0 and rng.random() < 0.5:
        bits = truncated_negation(acc, exact)
        if bits is not None:
            return bits
    roll = rng.random()
    if mode == "subnormal":
        return 0 if roll < 0.5 else (rng.getrandbits(1) <<
                                     (8 + man)) | (rng.randint(0, 1) << man) | rng.getrandbits(man)
    if mode == "special" and roll < 0.1:
        inf = 0xFF << man
        return rng.choice([inf, inf | 1 << (man - 1), 1 << (8 + man), 0]) | (rng.getrandbits(1) << (8 + man))
    if roll < 0.35:
        return 0
    if roll < 0.45:
        return random_acc(rng, acc)
    if exact == 0:
        return random_acc(rng, acc)
    bits = acc_with_exponent(rng, acc, exponent_of(exact) + rng.randint(-30, 30))
    return random_acc(rng, acc) if bits is None else bits


def build_case(rng, dtype, acc, group, block, mode):
    m_dim, n_dim = (1, 1) if mode == "subnormal" else (rng.randint(1, 2), rng.randint(1, 2))
    if mode == "tie":
        k_dim = group
    elif mode == "cancel":
        k_dim = 2 * block
    else:
        k_dim = group * rng.randint(1, 2 * block // group + 2)
    blocks = -(-k_dim // block)
    if mode == "extreme":
        target = rng.choice([rng.randint(70, 140), rng.randint(-210, -100), rng.randint(-254, -200)])
    else:
        target = rng.randint(-12, 12)
    a = [[element(rng, dtype, mode) for _ in range(k_dim)] for _ in range(m_dim)]
    b = [[element(rng, dtype, mode) for _ in range(n_dim)] for _ in range(k_dim)]
    if mode == "subnormal":
        unscaled = exact_dot(dtype, a[0], [row[0] for row in b], [127] * blocks, [127] * blocks, block, k_dim)
        target = -136 - (exponent_of(unscaled) if unscaled else 0) + rng.randint(-12, 10)
    sa = [[scale_code(rng, mode, target // 2) for _ in range(blocks)] for _ in range(m_dim)]
    sb = [[scale_code(rng, mode, target - target // 2) for _ in range(n_dim)] for _ in range(blocks)]
    if mode == "cancel":
        for i in range(m_dim):
            sa[i][1] = sa[i][0]
            for k in range(block):
                neg = negate(dtype, a[i][k])
                a[i][block + k] = neg if neg is not None else a[i][block + k]
            if rng.random() < 0.5:
                a[i][block + rng.randrange(block)] = finite_code(rng, dtype)
        for kb_row in range(block):
            b[block + kb_row] = list(b[kb_row])
        sb[1] = list(sb[0])
    return a, b, sa, sb


def exact_dot(dtype, a_row, b_col, sa_row, sb_col, block, k_end):
    total = Fraction(0)
    for k in range(k_end):
        if is_special(dtype, a_row[k]) or is_special(dtype,
                                                     b_col[k]) or 255 in (sa_row[k // block], sb_col[k // block]):
            return Fraction(0)
        s = sa_row[k // block] + sb_col[k // block] - 254
        total += elem_value(dtype, a_row[k]) * elem_value(dtype, b_col[k]) * Fraction(2)**s
    return total


class Golden:

    def __init__(self, checkout):
        pkg = Path(checkout).resolve() / "PyGolden"
        spec = importlib.util.spec_from_file_location("PyGolden",
                                                      pkg / "__init__.py",
                                                      submodule_search_locations = [str(pkg)])
        sys.modules["PyGolden"] = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sys.modules["PyGolden"])
        importlib.import_module("PyGolden.fp_functions")  # before norm_round: their imports are circular
        from PyGolden import mxcore_gemm_functions as gemm
        from PyGolden.fp9 import FP9
        from PyGolden.fp_accumulator import FPAccumulator
        from PyGolden.scale import Scale

        self.gemm, self.FP9, self.FPAccumulator, self.Scale = gemm, FP9, FPAccumulator, Scale
        self.captured = None
        gemm.MEMORY_EXPORT = True
        gemm.write_to_memory_file = self._capture
        gemm.write_to_c_header = lambda **kw: None
        self._check_decoding()

    def _capture(self, **kw):
        self.captured = kw["result_matrix"]

    def _check_decoding(self):
        for dtype in ELEMS:
            for code in range(1 << width(dtype)):
                v = self.FP9(dtype, fp9_binary(dtype, code)).value
                if is_special(dtype, code):
                    assert math.isnan(v) or math.isinf(v), (dtype, code)
                else:
                    assert Fraction(v) == elem_value(dtype, code), (dtype, code, v)

    def run(self, dtype, acc, vs, group, block, a, b, sa, sb, pre):
        fp9 = lambda c: self.FP9(dtype, fp9_binary(dtype, c))
        pre_m = [[self.FPAccumulator(acc_float(acc, x), acc) for x in row] for row in pre]
        self.captured = None
        with contextlib.redirect_stdout(io.StringIO()):
            self.gemm.mxcore_gemm([[fp9(c) for c in row] for row in a], [[fp9(c) for c in row] for row in b],
                                  [[self.Scale(c - 127) for c in row] for row in sa],
                                  [[self.Scale(c - 127) for c in row] for row in sb],
                                  hardware_vector_size = vs,
                                  vector_size = group,
                                  num_compute_units = len(b[0]),
                                  num_out_buffers = len(a),
                                  data_type = dtype,
                                  acc_data_type = acc,
                                  BLOCK_SIZE = block,
                                  preload_matrix = pre_m)
        return [[int(x.binary, 2) for x in row] for row in self.captured]


def configs():
    for vs in (8, 16, 32):
        for dtype in ELEMS:
            for acc in ACCS:
                group, block = (2 * vs, 64) if dtype == "FP4" else (vs, 32)
                yield dtype, acc, vs, group, block


def main():
    parser = argparse.ArgumentParser(description = __doc__)
    parser.add_argument("checkout", help = "MXCore checkout that contains PyGolden/")
    parser.add_argument("output")
    parser.add_argument("--cases", type = int, default = len(MODES), help = "GEMM cases per configuration")
    parser.add_argument("--seed", type = int, default = 2026)
    parser.add_argument("--source", default = "", help = "revision of the checkout, written to the header")
    args = parser.parse_args()
    golden = Golden(args.checkout)
    rng = random.Random(args.seed)
    hx = lambda xs: " ".join(f"{x:x}" for x in xs)
    lines, errors = [], 0
    for dtype, acc, vs, group, block in configs():
        for case in range(args.cases):
            mode = MODES[case % len(MODES)]
            a, b, sa, sb = build_case(rng, dtype, acc, group, block, mode)
            cols = [[b[k][j] for k in range(len(b))] for j in range(len(b[0]))]
            sbc = [[sb[kb][j] for kb in range(len(sb))] for j in range(len(b[0]))]
            first = group if mode == "tie" else len(b)
            pre = [[
                preload(rng, acc, mode, exact_dot(dtype, a[i], cols[j], sa[i], sbc[j], block, first))
                for j in range(len(cols))
            ]
                   for i in range(len(a))]
            try:
                out = golden.run(dtype, acc, vs, group, block, a, b, sa, sb, pre)
            except Exception as exc:
                errors += 1
                lines.append(f"# PyGolden raised {type(exc).__name__}: {exc} ({dtype} {acc} VS{vs} {mode})")
                continue
            for i in range(len(a)):
                for j in range(len(cols)):
                    lines.append(f"{mode} {ELEMS[dtype][0]} {ACCS[acc][0]} {group} {block} {len(b)} ; {hx(sa[i])} ; "
                                 f"{hx(a[i])} ; {hx(sbc[j])} ; {hx(cols[j])} ; {pre[i][j]:x} ; {out[i][j]:x}")
    header = ("# mode elem acc group block n ; a_scales ; a_elems ; b_scales ; b_elems ; acc_in ; acc_out\n"
              f"# MXCore PyGolden {args.source}: mxcore_gemm, hardware VS 8/16/32, int8 elements of weight 1\n")
    Path(args.output).write_text(header + "\n".join(lines) + "\n")
    print(f"{sum(not x.startswith('#') for x in lines)} vectors, {errors} PyGolden exceptions")


if __name__ == "__main__":
    main()
