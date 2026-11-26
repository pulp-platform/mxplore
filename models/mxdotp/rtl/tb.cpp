/*
 * Copyright 2026 ETH Zurich and University of Bologna
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <map>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include "mxdotp/mxdotp.h"

namespace {

enum Src { FP8, FP8ALT, FP6, FP6ALT, FP4, INT8, NSRC };
const char* const kSrc[NSRC] = {"fp8", "fp8alt", "fp6", "fp6alt", "fp4", "int8"};
const unsigned kFpnewFmt[NSRC] = {3, 5, 6, 7, 8, 3};
const unsigned kWidth[NSRC] = {8, 8, 6, 6, 4, 8};
const unsigned kBlock[NSRC] = {8, 8, 32, 32, 16, 8};
const unsigned kMan[NSRC] = {2, 3, 2, 3, 1, 0};
const unsigned kUnroll = 8;
const int NRM = 6;
const char* const kRm[NRM] = {"rne", "rtz", "rdn", "rup", "rmm", "rod"};
const mxp_round_mode kMxpRm[NRM] = {MXP_RND_NEAREST_EVEN, MXP_RND_TOWARD_ZERO,  MXP_RND_DOWN,
                                    MXP_RND_UP,           MXP_RND_NEAREST_AWAY, MXP_RND_ODD};

struct Op {
  int src = 0, rm = 0;
  bool bf16 = false;
  uint64_t wa = 0, wb = 0;
  uint8_t sa = 127, sb = 127;
  uint32_t acc = 0;
  std::vector<uint32_t> ea, eb;
};

struct Operands {
  mxp_block_format bf;
  uint8_t pa[24], pb[24];
  mxp_mx_operand x, y;
  mxp_format acc;

  explicit Operands(const Op& op) {
    const size_t n = op.ea.size();
    bf.elem = mxp_mxdotp_elem_format(static_cast<mxp_mxdotp_src>(op.src));
    bf.scale = mxp_fmt_ocp_e8m0();
    bf.block_size = static_cast<uint32_t>(n);
    std::memset(pa, 0, sizeof pa);
    std::memset(pb, 0, sizeof pb);
    mxp_pack(kWidth[op.src], op.ea.data(), n, pa, sizeof pa);
    mxp_pack(kWidth[op.src], op.eb.data(), n, pb, sizeof pb);
    x = {&bf, pa, &op.sa};
    y = {&bf, pb, &op.sb};
    acc = op.bf16 ? mxp_fmt_bfloat16() : mxp_fmt_binary32();
  }
  Operands(const Operands&) = delete;
};

struct Result {
  uint32_t bits, flags;
};

Result model(const Op& op) {
  uint32_t out = 0, fl = 0;
  if (mxp_mxdotp(static_cast<mxp_mxdotp_src>(op.src), op.bf16 ? MXP_MXDOTP_BF16 : MXP_MXDOTP_FP32, kMxpRm[op.rm],
                 op.ea.data(), op.eb.data(), op.ea.size(), op.sa, op.sb, op.acc, &out, &fl) != MXP_OK) {
    std::fprintf(stderr, "model rejected an operation\n");
    std::exit(2);
  }
  return {out, fl};
}

uint32_t dot_only(const Op& op) {
  const Operands o(op);
  uint64_t out = 0;
  uint32_t fl = 0;
  mxp_dot_exact(&o.x, &o.y, op.ea.size(), &o.acc, 0, &o.acc, mxp_rounding_ieee(), &out, &fl);
  return static_cast<uint32_t>(out);
}

double dot_value(const Op& op) {
  const Operands o(op);
  const mxp_format f64 = mxp_fmt_binary64();
  uint64_t out = 0;
  uint32_t fl = 0;
  double d = 0;
  mxp_dot_exact(&o.x, &o.y, op.ea.size(), &f64, 0, &f64, mxp_rounding_ieee(), &out, &fl);
  mxp_to_double(&f64, out, &d);
  return d;
}

bool special(int s, uint32_t c) {
  if (s == FP8) return ((c >> 2) & 0x1F) == 0x1F;
  if (s == FP8ALT) return (c & 0x7F) == 0x7F;
  return false;
}

class Gen {
 public:
  Gen(uint64_t seed, unsigned directed) : rng_(seed), directed_(directed) {}

  void block(std::deque<Op>& q) {
    const int src = static_cast<int>(pick({24, 24, 1, 1, 24, 24}));
    if (src != FP6 && src != FP6ALT) {
      q.push_back(make(src)[0]);
      return;
    }
    std::vector<Op> streams[kUnroll];
    for (unsigned j = 0; j < kUnroll; ++j) streams[j] = make(src);
    for (unsigned k = 0; k < 3; ++k) {
      for (unsigned j = 0; j < kUnroll; ++j) {
        q.push_back(streams[j][k]);
        if (u(8) == 0) q.push_back(make(static_cast<int>(pick({1, 1, 0, 0, 1, 1})))[0]);
      }
    }
  }

 private:
  std::vector<Op> make(int src) {
    std::vector<Op> out;
    Op op;
    op.src = src;
    const unsigned n = kBlock[src], w = kWidth[src];
    const unsigned mode = pick({60, 10, 10, 10, 10});
    std::vector<uint32_t> a(n), b(n);
    for (unsigned i = 0; i < n; ++i) {
      a[i] = elem(src, mode);
      b[i] = elem(src, mode);
    }
    if (mode == 3) {
      for (unsigned i = n / 2; i < n; ++i) {
        a[i] = a[i - n / 2];
        b[i] = neg(src, b[i - n / 2]);
      }
    }
    op.sa = scale();
    op.sb = scale();
    const unsigned t = u(100) < directed_ ? 1 + u(5) : 0;
    if (t == 1) (u(2) ? op.sa : op.sb) = 0xFF;
    if (t == 2) {
      const unsigned k = u(n);
      for (unsigned i = 0; i < n; ++i) {
        if (i != k) a[i] = b[i] = 0;
      }
      if (u(2)) {
        a[k] = pow2(src, a[k]);
        b[k] = pow2(src, b[k]);
      }
    }
    if (t == 4 && u(2)) std::fill(a.begin(), a.end(), 0u);
    if (t == 4 && u(4) == 0) set_scales(op, 138 - kShift[u(10)]);
    if (t == 3 || t == 5) {
      Op whole = op;
      whole.ea = a;
      whole.eb = b;
      whole.sa = whole.sb = 127;
      const double d = dot_value(whole);
      if (d != 0 && std::isfinite(d)) {
        const int target = t == 3 ? -123 - static_cast<int>(u(34)) : 120 + static_cast<int>(u(10));
        set_scales(op, 254 + target - std::ilogb(d));
      }
    }
    uint8_t pa[24] = {}, pb[24] = {};
    mxp_pack(w, a.data(), n, pa, sizeof pa);
    mxp_pack(w, b.data(), n, pb, sizeof pb);
    const unsigned parts = (src == FP6 || src == FP6ALT) ? 3 : 1;
    const unsigned lo[3] = {0, 10, 21}, hi[3] = {10, 21, 32};
    for (unsigned k = 0; k < parts; ++k) {
      Op p = op;
      std::memcpy(&p.wa, pa + 8 * k, 8);
      std::memcpy(&p.wb, pb + 8 * k, 8);
      const unsigned l = parts == 3 ? lo[k] : 0, h = parts == 3 ? hi[k] : n;
      p.ea.assign(a.begin() + l, a.begin() + h);
      p.eb.assign(b.begin() + l, b.begin() + h);
      p.rm = static_cast<int>(u(NRM));
      p.bf16 = u(2) != 0;
      switch (t) {
        case 2:
          p.acc = exact_acc(p);
          break;
        case 3:
          p.acc = acc_code(p.bf16, u(3), u(2) != 0);
          break;
        case 4:
          p.acc = boundary_acc(p);
          break;
        case 5:
          p.acc = acc_code(p.bf16, 252 + u(3), u(2) != 0);
          break;
        default:
          p.acc = accumulator(p);
          break;
      }
      out.push_back(p);
    }
    return out;
  }

  uint32_t u(uint32_t n) { return std::uniform_int_distribution<uint32_t>(0, n - 1)(rng_); }

  unsigned pick(std::initializer_list<unsigned> weights) {
    unsigned total = 0, i = 0;
    for (unsigned x : weights) total += x;
    unsigned r = u(total);
    for (unsigned x : weights) {
      if (r < x) return i;
      r -= x;
      ++i;
    }
    return i - 1;
  }

  static void set_scales(Op& op, int s) {
    s = s < 0 ? 0 : (s > 508 ? 508 : s);
    op.sa = static_cast<uint8_t>(s / 2);
    op.sb = static_cast<uint8_t>(s - s / 2);
  }

  static uint32_t neg(int s, uint32_t c) {
    if (s == INT8) return (0x100 - c) & 0xFF;
    return c ^ (1u << (kWidth[s] - 1));
  }

  uint32_t pow2(int s, uint32_t c) {
    if (s == INT8) return ((u(2) ? 0x100u - (1u << u(7)) : (1u << u(7)))) & 0xFF;
    return c & ~((1u << kMan[s]) - 1);
  }

  uint32_t elem(int s, unsigned mode) {
    const uint32_t codes = 1u << kWidth[s];
    for (;;) {
      uint32_t c = u(codes);
      if (mode == 2 && u(10) < 6) c = 0;
      if (mode == 3 && s == INT8 && c == 0x80) continue;
      if (mode != 1 && special(s, c)) continue;
      return c;
    }
  }

  uint8_t scale() {
    switch (pick({70, 20, 5, 5})) {
      case 0:
        return static_cast<uint8_t>(107 + u(41));
      case 1:
        return static_cast<uint8_t>(u(255));
      case 2:
        return static_cast<uint8_t>(u(2) ? u(8) : 247 + u(8));
      default:
        return static_cast<uint8_t>(u(256));
    }
  }

  uint32_t acc_code(bool bf16, unsigned e, bool s) {
    const unsigned mbits = bf16 ? 7 : 23;
    return (s ? (bf16 ? 0x8000u : 0x80000000u) : 0u) | (e << mbits) | u(1u << mbits);
  }

  uint32_t exact_acc(const Op& p) {
    const double v = dot_value(p);
    if (v == 0 || !std::isfinite(v)) return accumulator(p);
    const mxp_format f = p.bf16 ? mxp_fmt_bfloat16() : mxp_fmt_binary32();
    switch (u(3)) {
      case 0: {
        uint64_t c = 0;
        uint32_t fl = 0;
        mxp_from_double(&f, -v, mxp_rounding_make(MXP_RND_TOWARD_ZERO, MXP_OVF_SATURATE, 0), &c, &fl);
        return static_cast<uint32_t>(c);
      }
      case 1: {
        const int e = std::ilogb(std::fabs(v)) + 1 + (p.bf16 ? 7 : 23) + 127;
        if (e >= 1 && e <= 254) return acc_code(p.bf16, static_cast<unsigned>(e), u(2) != 0);
        return accumulator(p);
      }
      default:
        return u(2) ? (p.bf16 ? 0x8000u : 0x80000000u) : 0u;
    }
  }

  uint32_t boundary_acc(const Op& p) {
    if (u(4) == 0) return acc_code(p.bf16, 0, u(2) != 0) & (u(2) ? ~0u : (p.bf16 ? 0x8000u : 0x80000000u));
    const int e = kShift[u(10)] + p.sa + p.sb - 138;
    if (e == 1 && u(2)) return acc_code(p.bf16, 0, u(2) != 0) | 1u;
    if (e >= 1 && e <= 254) return acc_code(p.bf16, static_cast<unsigned>(e), u(2) != 0);
    return accumulator(p);
  }

  uint32_t accumulator(const Op& op) {
    const unsigned mbits = op.bf16 ? 7 : 23, width = op.bf16 ? 16 : 32;
    const uint32_t sign = 1u << (width - 1), mask = (width == 32) ? 0xFFFFFFFFu : 0xFFFFu;
    const uint32_t inf = 0xFFu << mbits;
    const uint32_t dot = dot_only(op), mag = dot & ~sign & mask;
    const bool dot_ok = mag != 0 && mag < inf;
    const int dexp = static_cast<int>(mag >> mbits);
    auto make_acc = [&](int e, bool s) {
      e = e < 1 ? 1 : (e > 254 ? 254 : e);
      return (s ? sign : 0) | (static_cast<uint32_t>(e) << mbits) | (u(1u << mbits));
    };
    switch (pick({15, 15, 30, 10, 10, 8, 12})) {
      case 0:
        return u(2) ? sign : 0;
      case 1:
        if (dot_ok) {
          const int64_t m = static_cast<int64_t>(mag) + static_cast<int64_t>(u(9)) - 4;
          const uint32_t c = (m > 0 && m < inf) ? static_cast<uint32_t>(m) : mag;
          return c | ((dot & sign) ^ sign);
        }
        break;
      case 2:
        if (dot_ok) return make_acc(dexp + static_cast<int>(u(61)) - 30, u(2) != 0);
        break;
      case 3:
        if (dot_ok) return make_acc(dexp + (u(2) ? 1 : -1) * static_cast<int>(60 + u(41)), u(2) != 0);
        break;
      case 4:
        return (u(2) ? sign : 0) | (u(2) << mbits) | u(1u << mbits);
      case 5:
        return make_acc(247 + static_cast<int>(u(8)), u(2) != 0);
      default:
        break;
    }
    return static_cast<uint32_t>(rng_()) & mask;
  }

  static constexpr int kShift[10] = {68, 69, 70, 71, 72, -22, -23, -24, -25, -26};
  std::mt19937_64 rng_;
  unsigned directed_;
};

constexpr int Gen::kShift[10];

uint32_t rtl_flags(unsigned status) { return (status & 7u) | ((status >> 4) & 1u) << 3 | ((status >> 3) & 1u) << 4; }

void print_op(const char* tag, const Op& op, uint32_t rtl, uint32_t rfl, const Result& m) {
  std::printf("%s %s %s %s sa=%u sb=%u acc=%0*x a=[", tag, kSrc[op.src], op.bf16 ? "bf16" : "fp32", kRm[op.rm], op.sa,
              op.sb, op.bf16 ? 4 : 8, op.acc);
  for (size_t i = 0; i < op.ea.size(); ++i) std::printf("%s%x", i ? " " : "", op.ea[i]);
  std::printf("] b=[");
  for (size_t i = 0; i < op.eb.size(); ++i) std::printf("%s%x", i ? " " : "", op.eb[i]);
  std::printf("] rtl=%0*x/%x model=%0*x/%x\n", op.bf16 ? 4 : 8, rtl, rfl, op.bf16 ? 4 : 8, m.bits, m.flags);
}

struct State {
  State(uint64_t s, uint64_t ops, uint64_t print, unsigned directed)
      : gen(s, directed), seed(s), count(ops), max_print(print) {}
  Gen gen;
  FILE* dump = nullptr;
  uint64_t dump_left = 0;
  std::deque<Op> pending, inflight;
  std::map<std::tuple<int, int, int>, std::tuple<uint64_t, uint64_t, uint64_t>> stats;
  std::map<std::string, uint64_t> cov;
  uint64_t seed, count, max_print, issued = 0, done = 0, bad = 0, flag_bad = 0, box_bad = 0, printed = 0;
};

void cover(State& s, const Op& op, uint32_t rtl, uint32_t rfl) {
  const unsigned m = op.bf16 ? 7 : 23;
  const uint32_t e = (op.acc >> m) & 0xFF, man = op.acc & ((1u << m) - 1);
  bool spec = op.sa == 0xFF || op.sb == 0xFF || e == 0xFF;
  for (size_t i = 0; i < op.ea.size(); ++i) spec = spec || special(op.src, op.ea[i]) || special(op.src, op.eb[i]);
  if (spec) {
    ++s.cov["path: special input"];
  } else {
    const int shift = static_cast<int>(e) + (e == 0 && man != 0 ? 1 : 0) - op.sa - op.sb + 138;
    if (shift > 70)
      ++s.cov["path: accumulator above the window"];
    else if (shift < -24 && dot_value(op) == 0)
      ++s.cov["path: zero sum, accumulator below the window"];
    else
      ++s.cov["path: regular"];
    if (shift >= 68 && shift <= 72) ++s.cov["input: shift within 2 of the upper bound"];
    if (shift >= -26 && shift <= -22) ++s.cov["input: shift within 2 of the lower bound"];
  }
  const uint32_t re = (rtl >> m) & 0xFF, rman = rtl & ((1u << m) - 1), rs = rtl >> (op.bf16 ? 15 : 31);
  if (re == 0xFF)
    ++s.cov[rman ? "result: NaN" : "result: infinity"];
  else if (re == 0 && rman == 0)
    ++s.cov[rs ? "result: -0" : "result: +0"];
  else if (re == 0)
    ++s.cov["result: subnormal"];
  else if (re == 1 && rman == 0)
    ++s.cov["result: smallest normal"];
  if (rfl & MXP_FLAG_INVALID) ++s.cov["flag: invalid"];
  if (rfl & MXP_FLAG_OVERFLOW) ++s.cov["flag: overflow"];
  if (rfl & MXP_FLAG_UNDERFLOW) ++s.cov["flag: underflow"];
  if (rfl & MXP_FLAG_INEXACT) ++s.cov["flag: inexact"];
  if (op.sa == 0xFF || op.sb == 0xFF) ++s.cov["input: NaN scale"];
}

State* g_state = nullptr;

}  // namespace

extern "C" int tb_init(long long seed, long long ops, long long max_print, int directed, const char* dump,
                       long long dump_n) {
  delete g_state;
  g_state = new State(static_cast<uint64_t>(seed), static_cast<uint64_t>(ops), static_cast<uint64_t>(max_print),
                      static_cast<unsigned>(directed));
  if (dump && *dump && dump_n > 0) {
    g_state->dump = std::fopen(dump, "w");
    g_state->dump_left = static_cast<uint64_t>(dump_n);
  }
  return 0;
}

extern "C" int tb_next(long long* a, long long* b, long long* c, int* rm, int* is_int, int* src_fmt, int* dst_fmt) {
  State& s = *g_state;
  if (s.issued >= s.count) return 0;
  if (s.pending.empty()) s.gen.block(s.pending);
  const Op& op = s.pending.front();
  const uint64_t acc = op.bf16 ? (0xFFFF0000u | op.acc) : op.acc;
  *a = static_cast<long long>(op.wa);
  *b = static_cast<long long>(op.wb);
  *c = static_cast<long long>(acc | (static_cast<uint64_t>(op.sa) << 32) | (static_cast<uint64_t>(op.sb) << 40));
  *rm = op.rm;
  *is_int = op.src == INT8;
  *src_fmt = static_cast<int>(kFpnewFmt[op.src]);
  *dst_fmt = op.bf16 ? 4 : 0;
  s.inflight.push_back(op);
  s.pending.pop_front();
  ++s.issued;
  return 1;
}

extern "C" void tb_check(long long result, int status) {
  State& s = *g_state;
  if (s.inflight.empty()) {
    std::fprintf(stderr, "unexpected output\n");
    std::exit(2);
  }
  const Op op = s.inflight.front();
  s.inflight.pop_front();
  const Result m = model(op);
  const uint32_t res = static_cast<uint32_t>(result);
  const uint32_t rtl = op.bf16 ? (res & 0xFFFFu) : res;
  const uint32_t rfl = rtl_flags(static_cast<unsigned>(status));
  auto& st = s.stats[std::make_tuple(op.src, op.bf16 ? 1 : 0, op.rm)];
  ++std::get<0>(st);
  if (op.bf16 && (res >> 16) != 0xFFFFu) ++s.box_bad;
  cover(s, op, rtl, rfl);
  if (s.dump && s.dump_left) {
    --s.dump_left;
    std::fprintf(s.dump, "%s %s %s %02x %02x %0*x ", kSrc[op.src], op.bf16 ? "bf16" : "fp32", kRm[op.rm], op.sa, op.sb,
                 op.bf16 ? 4 : 8, op.acc);
    for (size_t i = 0; i < op.ea.size(); ++i) std::fprintf(s.dump, "%s%x", i ? "," : "", op.ea[i]);
    std::fputc(' ', s.dump);
    for (size_t i = 0; i < op.eb.size(); ++i) std::fprintf(s.dump, "%s%x", i ? "," : "", op.eb[i]);
    std::fprintf(s.dump, " %0*x %x\n", op.bf16 ? 4 : 8, rtl, rfl);
    if (!s.dump_left) std::fclose(s.dump);
  }
  if (rtl != m.bits) {
    ++s.bad;
    ++std::get<1>(st);
    if (s.printed++ < s.max_print) print_op("RESULT", op, rtl, rfl, m);
  } else if (rfl != m.flags) {
    ++s.flag_bad;
    ++std::get<2>(st);
    if (s.printed++ < s.max_print) print_op("FLAGS ", op, rtl, rfl, m);
  }
  ++s.done;
}

extern "C" int tb_done() { return g_state->done >= g_state->count; }

extern "C" int tb_report() {
  const State& s = *g_state;
  std::printf("%-7s %-4s %-3s %10s %10s %10s\n", "src", "dst", "rm", "ops", "result", "flags");
  for (const auto& kv : s.stats) {
    std::printf("%-7s %-4s %-3s %10llu %10llu %10llu\n", kSrc[std::get<0>(kv.first)],
                std::get<1>(kv.first) ? "bf16" : "fp32", kRm[std::get<2>(kv.first)],
                static_cast<unsigned long long>(std::get<0>(kv.second)),
                static_cast<unsigned long long>(std::get<1>(kv.second)),
                static_cast<unsigned long long>(std::get<2>(kv.second)));
  }
  for (const auto& kv : s.cov) {
    std::printf("cov %-48s %10llu\n", kv.first.c_str(), static_cast<unsigned long long>(kv.second));
  }
  std::printf("seed %llu: %llu ops, %llu result mismatches, %llu flag-only mismatches, %llu bad NaN-boxes\n",
              static_cast<unsigned long long>(s.seed), static_cast<unsigned long long>(s.done),
              static_cast<unsigned long long>(s.bad), static_cast<unsigned long long>(s.flag_bad),
              static_cast<unsigned long long>(s.box_bad));
  std::fflush(stdout);
  return s.bad || s.flag_bad || s.box_bad;
}
