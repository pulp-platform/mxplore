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

#include "mxcore/mxcore.h"

namespace {

enum Src { FP8, FP8ALT, FP4, NSRC };
const char* const kSrc[NSRC] = {"fp8", "fp8alt", "fp4"};
const unsigned kFpnewFmt[NSRC] = {3, 5, 8};
const unsigned kWidth[NSRC] = {8, 8, 4};
const unsigned kElems[NSRC] = {32, 32, 64};
const unsigned kMan[NSRC] = {2, 3, 1};
const int NRM = 6;
const char* const kRm[NRM] = {"rne", "rtz", "rdn", "rup", "rmm", "rod"};
const mxp_round_mode kMxpRm[NRM] = {MXP_RND_NEAREST_EVEN, MXP_RND_TOWARD_ZERO,  MXP_RND_DOWN,
                                    MXP_RND_UP,           MXP_RND_NEAREST_AWAY, MXP_RND_ODD};
const int kAbove = 72, kBelow = -24;

struct Op {
  int src = 0, rm = 0;
  uint64_t wa[4] = {}, wb[4] = {};
  uint8_t sa = 127, sb = 127;
  uint32_t acc = 0;
  std::vector<uint32_t> ea, eb;
};

mxp_format elem_fmt(int s) {
  return s == FP8 ? mxp_fmt_ocp_e5m2() : s == FP8ALT ? mxp_fmt_ocp_e4m3() : mxp_fmt_ocp_e2m1();
}

bool special(int s, uint32_t c) {
  if (s == FP8) return ((c >> 2) & 0x1F) == 0x1F;
  if (s == FP8ALT) return (c & 0x7F) == 0x7F;
  return false;
}

uint64_t dot_code(const Op& op, const mxp_format& out_fmt) {
  const size_t n = op.ea.size();
  const mxp_block_format bf{elem_fmt(op.src), mxp_fmt_ocp_e8m0(), static_cast<uint32_t>(n)};
  uint8_t pa[64] = {}, pb[64] = {};
  mxp_pack(kWidth[op.src], op.ea.data(), n, pa, sizeof pa);
  mxp_pack(kWidth[op.src], op.eb.data(), n, pb, sizeof pb);
  const mxp_mx_operand x{&bf, pa, &op.sa}, y{&bf, pb, &op.sb};
  uint64_t out = 0;
  uint32_t fl = 0;
  mxp_dot_exact(&x, &y, n, &out_fmt, 0, &out_fmt, mxp_rounding_ieee(), &out, &fl);
  return out;
}

double dot_value(const Op& op) {
  const mxp_format f64 = mxp_fmt_binary64();
  double d = 0;
  mxp_to_double(&f64, dot_code(op, f64), &d);
  return d;
}

uint32_t model(const Op& op) {
  uint32_t out = 0;
  if (mxp_mxcore_dotp(static_cast<mxp_mxcore_src>(op.src), kMxpRm[op.rm], op.ea.data(), op.eb.data(), op.sa, op.sb,
                      op.acc, &out) != MXP_OK) {
    std::fprintf(stderr, "model rejected an operation\n");
    std::exit(2);
  }
  return out;
}

class Gen {
 public:
  Gen(uint64_t seed, unsigned directed) : rng_(seed), directed_(directed) {}

  Op make() {
    Op op;
    op.src = static_cast<int>(u(NSRC));
    const unsigned n = kElems[op.src];
    const unsigned mode = pick({60, 10, 10, 10, 10});
    std::vector<uint32_t> a(n), b(n);
    for (unsigned i = 0; i < n; ++i) {
      a[i] = elem(op.src, mode);
      b[i] = elem(op.src, mode);
    }
    if (mode == 3) {
      for (unsigned i = n / 2; i < n; ++i) {
        a[i] = a[i - n / 2];
        b[i] = b[i - n / 2] ^ (1u << (kWidth[op.src] - 1));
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
        a[k] &= ~((1u << kMan[op.src]) - 1);
        b[k] &= ~((1u << kMan[op.src]) - 1);
      }
    }
    if (t == 4 && u(2)) std::fill(a.begin(), a.end(), 0u);
    if (t == 4 && u(4) == 0) set_scales(op, 138 - kShift[u(10)]);
    op.ea = a;
    op.eb = b;
    if (t == 3 || t == 5) {
      Op unit = op;
      unit.sa = unit.sb = 127;
      const double d = dot_value(unit);
      if (d != 0 && std::isfinite(d)) {
        const int target = t == 3 ? -123 - static_cast<int>(u(34)) : 120 + static_cast<int>(u(10));
        set_scales(op, 254 + target - std::ilogb(d));
      }
    }
    uint8_t pa[32] = {}, pb[32] = {};
    mxp_pack(kWidth[op.src], a.data(), n, pa, sizeof pa);
    mxp_pack(kWidth[op.src], b.data(), n, pb, sizeof pb);
    std::memcpy(op.wa, pa, sizeof pa);
    std::memcpy(op.wb, pb, sizeof pb);
    op.rm = static_cast<int>(u(NRM));
    switch (t) {
      case 2:
        op.acc = exact_acc(op);
        break;
      case 3:
        op.acc = acc_code(u(3), u(2) != 0);
        break;
      case 4:
        op.acc = boundary_acc(op);
        break;
      case 5:
        op.acc = acc_code(252 + u(3), u(2) != 0);
        break;
      default:
        op.acc = accumulator(op);
        break;
    }
    return op;
  }

 private:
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

  uint32_t elem(int s, unsigned mode) {
    for (;;) {
      uint32_t c = u(1u << kWidth[s]);
      if (mode == 2 && u(10) < 6) c = 0;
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

  uint32_t acc_code(unsigned e, bool s) { return (s ? 0x80000000u : 0u) | (e << 23) | u(1u << 23); }

  uint32_t exact_acc(const Op& p) {
    const double v = dot_value(p);
    if (v == 0 || !std::isfinite(v)) return accumulator(p);
    const mxp_format f = mxp_fmt_binary32();
    switch (u(3)) {
      case 0: {
        uint64_t c = 0;
        uint32_t fl = 0;
        mxp_from_double(&f, -v, mxp_rounding_make(MXP_RND_TOWARD_ZERO, MXP_OVF_SATURATE, 0), &c, &fl);
        return static_cast<uint32_t>(c);
      }
      case 1: {
        const int e = std::ilogb(std::fabs(v)) + 1 + 23 + 127;
        if (e >= 1 && e <= 254) return acc_code(static_cast<unsigned>(e), u(2) != 0);
        return accumulator(p);
      }
      default:
        return u(2) ? 0x80000000u : 0u;
    }
  }

  uint32_t boundary_acc(const Op& p) {
    if (u(4) == 0) return acc_code(0, u(2) != 0) & (u(2) ? ~0u : 0x80000000u);
    const int e = kShift[u(10)] + p.sa + p.sb - 138;
    if (e == 1 && u(2)) return acc_code(0, u(2) != 0) | 1u;
    if (e >= 1 && e <= 254) return acc_code(static_cast<unsigned>(e), u(2) != 0);
    return accumulator(p);
  }

  uint32_t accumulator(const Op& op) {
    const uint32_t dot = static_cast<uint32_t>(dot_code(op, mxp_fmt_binary32())), mag = dot & 0x7FFFFFFFu;
    const bool dot_ok = mag != 0 && mag < 0x7F800000u;
    const int dexp = static_cast<int>(mag >> 23);
    auto make_acc = [&](int e, bool s) { return acc_code(static_cast<unsigned>(std::min(254, std::max(1, e))), s); };
    switch (pick({15, 15, 30, 10, 10, 8, 12})) {
      case 0:
        return u(2) ? 0x80000000u : 0u;
      case 1:
        if (dot_ok) {
          const int64_t m = static_cast<int64_t>(mag) + static_cast<int64_t>(u(9)) - 4;
          const uint32_t c = (m > 0 && m < 0x7F800000) ? static_cast<uint32_t>(m) : mag;
          return c | ((dot & 0x80000000u) ^ 0x80000000u);
        }
        break;
      case 2:
        if (dot_ok) return make_acc(dexp + static_cast<int>(u(61)) - 30, u(2) != 0);
        break;
      case 3:
        if (dot_ok) return make_acc(dexp + (u(2) ? 1 : -1) * static_cast<int>(60 + u(41)), u(2) != 0);
        break;
      case 4:
        return (u(2) ? 0x80000000u : 0u) | (u(2) << 23) | u(1u << 23);
      case 5:
        return make_acc(247 + static_cast<int>(u(8)), u(2) != 0);
      default:
        break;
    }
    return static_cast<uint32_t>(rng_());
  }

  static constexpr int kShift[10] = {70, 71, 72, 73, 74, -22, -23, -24, -25, -26};
  std::mt19937_64 rng_;
  unsigned directed_;
};

constexpr int Gen::kShift[10];

struct State {
  State(uint64_t s, uint64_t ops, uint64_t print, unsigned directed)
      : gen(s, directed), seed(s), count(ops), max_print(print) {}
  Gen gen;
  FILE* dump = nullptr;
  uint64_t dump_left = 0;
  std::deque<Op> inflight;
  std::map<std::tuple<int, int>, std::tuple<uint64_t, uint64_t>> stats;
  std::map<std::string, uint64_t> cov;
  uint64_t seed, count, max_print, issued = 0, done = 0, bad = 0, printed = 0;
};

State* g_state = nullptr;

void cover(State& s, const Op& op, uint32_t rtl) {
  const uint32_t e = (op.acc >> 23) & 0xFF, man = op.acc & 0x7FFFFF;
  bool spec = op.sa == 0xFF || op.sb == 0xFF || e == 0xFF;
  for (size_t i = 0; i < op.ea.size(); ++i) spec = spec || special(op.src, op.ea[i]) || special(op.src, op.eb[i]);
  if (spec) {
    ++s.cov["path: special input"];
  } else {
    const int shift = static_cast<int>(e) + (e == 0 && man != 0 ? 1 : 0) - op.sa - op.sb + 138;
    if (shift > kAbove)
      ++s.cov["path: accumulator above the window"];
    else if (shift < kBelow && dot_value(op) == 0)
      ++s.cov["path: zero sum, accumulator below the window"];
    else
      ++s.cov["path: regular"];
    if (shift >= kAbove - 2 && shift <= kAbove + 2) ++s.cov["input: shift within 2 of the upper bound"];
    if (shift >= kBelow - 2 && shift <= kBelow + 2) ++s.cov["input: shift within 2 of the lower bound"];
  }
  const uint32_t re = (rtl >> 23) & 0xFF, rman = rtl & 0x7FFFFF;
  if (re == 0xFF)
    ++s.cov[rman ? "result: NaN" : "result: infinity"];
  else if (re == 0 && rman == 0)
    ++s.cov[rtl >> 31 ? "result: -0" : "result: +0"];
  else if (re == 0)
    ++s.cov["result: subnormal"];
  if (op.sa == 0xFF || op.sb == 0xFF) ++s.cov["input: NaN scale"];
}

void print_op(const char* tag, const Op& op, uint32_t rtl, uint32_t m) {
  std::printf("%s %s %s sa=%u sb=%u acc=%08x a=[", tag, kSrc[op.src], kRm[op.rm], op.sa, op.sb, op.acc);
  for (size_t i = 0; i < op.ea.size(); ++i) std::printf("%s%x", i ? " " : "", op.ea[i]);
  std::printf("] b=[");
  for (size_t i = 0; i < op.eb.size(); ++i) std::printf("%s%x", i ? " " : "", op.eb[i]);
  std::printf("] rtl=%08x model=%08x\n", rtl, m);
}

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

extern "C" int tb_next(long long* a, long long* b, int* sa, int* sb, int* acc, int* rm, int* src_fmt) {
  State& s = *g_state;
  if (s.issued >= s.count) return 0;
  const Op op = s.gen.make();
  for (int i = 0; i < 4; ++i) {
    a[i] = static_cast<long long>(op.wa[i]);
    b[i] = static_cast<long long>(op.wb[i]);
  }
  *sa = op.sa;
  *sb = op.sb;
  *acc = static_cast<int>(op.acc);
  *rm = op.rm;
  *src_fmt = static_cast<int>(kFpnewFmt[op.src]);
  s.inflight.push_back(op);
  ++s.issued;
  return 1;
}

extern "C" void tb_check(int result) {
  State& s = *g_state;
  if (s.inflight.empty()) {
    std::fprintf(stderr, "unexpected output\n");
    std::exit(2);
  }
  const Op op = s.inflight.front();
  s.inflight.pop_front();
  const uint32_t rtl = static_cast<uint32_t>(result), m = model(op);
  auto& st = s.stats[std::make_tuple(op.src, op.rm)];
  ++std::get<0>(st);
  cover(s, op, rtl);
  if (s.dump && s.dump_left) {
    --s.dump_left;
    const int digits = kWidth[op.src] / 4;
    std::fprintf(s.dump, "%s %s %02x %02x %08x ", kSrc[op.src], kRm[op.rm], op.sa, op.sb, op.acc);
    for (uint32_t c : op.ea) std::fprintf(s.dump, "%0*x", digits, c);
    std::fputc(' ', s.dump);
    for (uint32_t c : op.eb) std::fprintf(s.dump, "%0*x", digits, c);
    std::fprintf(s.dump, " %08x\n", rtl);
    if (!s.dump_left) std::fclose(s.dump);
  }
  if (rtl != m) {
    ++s.bad;
    ++std::get<1>(st);
    if (s.printed++ < s.max_print) print_op("RESULT", op, rtl, m);
  }
  ++s.done;
}

extern "C" int tb_done() { return g_state->done >= g_state->count; }

extern "C" int tb_report() {
  const State& s = *g_state;
  std::printf("%-7s %-3s %10s %10s\n", "src", "rm", "ops", "result");
  for (const auto& kv : s.stats) {
    std::printf("%-7s %-3s %10llu %10llu\n", kSrc[std::get<0>(kv.first)], kRm[std::get<1>(kv.first)],
                static_cast<unsigned long long>(std::get<0>(kv.second)),
                static_cast<unsigned long long>(std::get<1>(kv.second)));
  }
  for (const auto& kv : s.cov) {
    std::printf("cov %-48s %10llu\n", kv.first.c_str(), static_cast<unsigned long long>(kv.second));
  }
  std::printf("seed %llu: %llu ops, %llu result mismatches\n", static_cast<unsigned long long>(s.seed),
              static_cast<unsigned long long>(s.done), static_cast<unsigned long long>(s.bad));
  std::fflush(stdout);
  return s.bad != 0;
}
