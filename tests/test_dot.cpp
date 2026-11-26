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

#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <utility>

#include "dot_util.hpp"
#include "harness.hpp"

namespace {

using mxt::MxVec;

uint32_t f32_bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, sizeof b);
  return b;
}

uint64_t dot_exact(const MxVec& a, const MxVec& b, const mxp_format& out, mxp_rounding r, uint32_t* fl = nullptr,
                   const mxp_format* add_fmt = nullptr, uint64_t add = 0) {
  const mxp_mx_operand x = a.op(), y = b.op();
  uint64_t code = ~0ull;
  MXT_EQ(mxp_dot_exact(&x, &y, a.ecodes.size(), add_fmt, add, &out, r, &code, fl), MXP_OK);
  return code;
}

double exact_double_sum(const MxVec& a, const MxVec& b) {
  double s = 0;
  for (size_t i = 0; i < a.ecodes.size(); ++i) {
    const double t = a.elem(i) * b.elem(i);
    s += std::ldexp(t, std::ilogb(a.scale(i)) + std::ilogb(b.scale(i)));
  }
  return s;
}

void single_block_vs_host() {
  std::mt19937 rng(1);
  const mxp_block_format fmts[] = {mxp_bfmt_ocp_mxfp8_e4m3(), mxp_bfmt_ocp_mxfp6_e3m2(), mxp_bfmt_ocp_mxfp6_e2m3(),
                                   mxp_bfmt_ocp_mxfp4_e2m1(), mxp_bfmt_ocp_mxint8()};
  const mxp_format b32 = mxp_fmt_binary32(), b64 = mxp_fmt_binary64();
  long cases = 0;
  for (const auto& fa : fmts) {
    for (const auto& fb : fmts) {
      for (int it = 0; it < 400; ++it) {
        const MxVec a = mxt::random_vec(fa, 32, rng, -127, 127);
        const MxVec b = mxt::random_vec(fb, 32, rng, -127, 127);
        double s = 0;
        for (size_t i = 0; i < 32; ++i) s += a.elem(i) * b.elem(i);
        s = std::ldexp(s, std::ilogb(a.scale(0)) + std::ilogb(b.scale(0)));
        mxt::context() = mxt::fmt("sum=%a", s);
        MXT_EQ(dot_exact(a, b, b32, mxp_rounding_ieee()), static_cast<uint64_t>(f32_bits(static_cast<float>(s))));
        uint64_t d64 = dot_exact(a, b, b64, mxp_rounding_ieee());
        double got64;
        std::memcpy(&got64, &d64, sizeof got64);
        if (s != 0) MXT_EQ(got64, s);
        ++cases;
      }
    }
  }
  std::printf("single-block host cases: %ld\n", cases);
}

void multi_block_vs_host() {
  std::mt19937 rng(2);
  const mxp_format b32 = mxp_fmt_binary32();
  struct Case {
    mxp_block_format a, b;
    int lo, hi;
  } cases[] = {{mxp_bfmt_ocp_mxfp4_e2m1(), mxp_bfmt_ocp_mxfp4_e2m1(), -3, 3},
               {mxp_bfmt_ocp_mxint8(), mxp_bfmt_ocp_mxint8(), -3, 3},
               {mxp_bfmt_ocp_mxfp6_e2m3(), mxp_bfmt_ocp_mxfp4_e2m1(), -3, 3},
               {mxp_bfmt_ocp_mxfp8_e4m3(), mxp_bfmt_ocp_mxfp8_e4m3(), -1, 1}};
  for (auto c : cases) {
    c.b.block_size = 16;
    for (int it = 0; it < 500; ++it) {
      const size_t n = 32 * 3 + rng() % 32;
      const MxVec a = mxt::random_vec(c.a, n, rng, c.lo, c.hi);
      const MxVec b = mxt::random_vec(c.b, n, rng, c.lo, c.hi);
      const double s = exact_double_sum(a, b);
      mxt::context() = mxt::fmt("n=%zu sum=%a", n, s);
      MXT_EQ(dot_exact(a, b, b32, mxp_rounding_ieee()), static_cast<uint64_t>(f32_bits(static_cast<float>(s))));
    }
  }
}

void datapath_group1_vs_fmaf() {
  std::mt19937 rng(3);
  const mxp_block_format fmts[] = {mxp_bfmt_ocp_mxfp8_e4m3(), mxp_bfmt_ocp_mxfp8_e5m2(), mxp_bfmt_ocp_mxfp4_e2m1(),
                                   mxp_bfmt_ocp_mxint8()};
  mxp_datapath dp{};
  dp.acc = mxp_fmt_binary32();
  dp.acc_rounding = mxp_rounding_ieee();
  dp.group = 1;
  for (const auto& f : fmts) {
    for (int it = 0; it < 300; ++it) {
      const size_t n = 1 + rng() % 100;
      const MxVec a = mxt::random_vec(f, n, rng, -20, 20);
      const MxVec b = mxt::random_vec(f, n, rng, -20, 20);
      float acc =
          std::ldexp(static_cast<float>(static_cast<int>(rng() % 2001) - 1000), static_cast<int>(rng() % 21) - 10);
      const uint32_t acc0 = f32_bits(acc);
      for (size_t i = 0; i < n; ++i) {
        acc = std::fmaf(static_cast<float>(a.value(i)), static_cast<float>(b.value(i)), acc);
      }
      const mxp_mx_operand x = a.op(), y = b.op();
      uint64_t got = 0;
      MXT_EQ(mxp_dot_datapath(&dp, &x, &y, n, acc0, &got, nullptr), MXP_OK);
      mxt::context() = mxt::fmt("n=%zu", n);
      MXT_EQ(got, static_cast<uint64_t>(f32_bits(acc)));
    }
  }
}

void datapath_full_group_equals_exact() {
  std::mt19937 rng(4);
  const mxp_format b32 = mxp_fmt_binary32();
  mxp_datapath dp{};
  dp.acc = b32;
  dp.acc_rounding = mxp_rounding_make(MXP_RND_TOWARD_ZERO, MXP_OVF_SPECIAL, 0);
  dp.group = 0;
  for (int it = 0; it < 300; ++it) {
    const size_t n = 1 + rng() % 200;
    const MxVec a = mxt::random_vec(mxp_bfmt_ocp_mxfp8_e5m2(), n, rng, -127, 127);
    const MxVec b = mxt::random_vec(mxp_bfmt_ocp_mxfp6_e3m2(), n, rng, -127, 127);
    const uint64_t acc0 = rng() & 0x7F7FFFFFu;
    const mxp_mx_operand x = a.op(), y = b.op();
    uint64_t got = 0;
    MXT_EQ(mxp_dot_datapath(&dp, &x, &y, n, acc0, &got, nullptr), MXP_OK);
    MXT_EQ(got, dot_exact(a, b, b32, dp.acc_rounding, nullptr, &b32, acc0));
  }
}

MxVec from_codes(const mxp_block_format& bf, std::vector<uint32_t> e, std::vector<uint32_t> s) {
  MxVec v;
  v.bf = bf;
  v.ecodes = std::move(e);
  v.scodes = std::move(s);
  v.pack();
  return v;
}

void special_values() {
  const mxp_format b32 = mxp_fmt_binary32();
  const mxp_rounding ieee = mxp_rounding_ieee();
  const mxp_block_format e5 = mxp_bfmt_ocp_mxfp8_e5m2();
  const MxVec one = from_codes(e5, {0x3C, 0x3C}, {127});
  uint32_t fl = 0;
  MXT_EQ(dot_exact(from_codes(e5, {0x3C, 0x3C}, {255}), one, b32, ieee, &fl), 0x7FC00000u);
  MXT_EQ(fl, 0u);
  MXT_EQ(dot_exact(from_codes(e5, {0x7C, 0x00}, {127}), from_codes(e5, {0x00, 0x3C}, {127}), b32, ieee, &fl),
         0x7FC00000u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INVALID));
  fl = 0;
  MXT_EQ(dot_exact(from_codes(e5, {0x7C, 0xFC}, {127}), one, b32, ieee, &fl), 0x7FC00000u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INVALID));
  MXT_EQ(dot_exact(from_codes(e5, {0x7C, 0x3C}, {127}), one, b32, ieee), 0x7F800000u);
  MXT_EQ(dot_exact(from_codes(e5, {0x7C, 0x3C}, {127}), one, b32, mxp_rounding_saturate()), 0x7F7FFFFFu);
  const mxp_format e4m3 = mxp_fmt_ocp_e4m3();
  MXT_EQ(dot_exact(from_codes(e5, {0xFC, 0x3C}, {127}), one, e4m3, ieee), 0x7Fu);
  MXT_EQ(dot_exact(from_codes(e5, {0xFC, 0x3C}, {127}), one, e4m3, mxp_rounding_saturate()), 0xFEu);
  MXT_EQ(dot_exact(from_codes(e5, {0x7B, 0x7B}, {254}), from_codes(e5, {0x7B, 0x7B}, {254}), b32, ieee, &fl),
         0x7F800000u);

  const MxVec negz = from_codes(e5, {0x80, 0x80}, {127});
  const MxVec posz = from_codes(e5, {0x00, 0x00}, {127});
  MXT_EQ(dot_exact(negz, posz, b32, ieee), 0x80000000u);
  MXT_EQ(dot_exact(negz, negz, b32, ieee), 0x00000000u);
  MXT_EQ(dot_exact(from_codes(e5, {0x80, 0x00}, {127}), posz, b32, ieee), 0x00000000u);
  MXT_EQ(dot_exact(from_codes(e5, {0x80, 0x00}, {127}), posz, b32, mxp_rounding_make(MXP_RND_DOWN, MXP_OVF_SPECIAL, 0)),
         0x80000000u);
  const MxVec cancel = from_codes(e5, {0x3C, 0xBC}, {127});
  MXT_EQ(dot_exact(cancel, one, b32, ieee), 0x00000000u);
  MXT_EQ(dot_exact(cancel, one, b32, mxp_rounding_make(MXP_RND_DOWN, MXP_OVF_SPECIAL, 0)), 0x80000000u);
  MXT_EQ(dot_exact(negz, posz, b32, ieee, nullptr, &b32, 0x80000000u), 0x80000000u);
  MXT_EQ(dot_exact(negz, posz, b32, ieee, nullptr, &b32, 0x00000000u), 0x00000000u);

  const mxp_mx_operand x = one.op();
  uint64_t code = 0;
  MXT_EQ(mxp_dot_exact(&x, &x, 0, nullptr, 0, &b32, ieee, &code, nullptr), MXP_OK);
  MXT_EQ(code, 0u);
  MXT_EQ(mxp_dot_exact(&x, &x, 0, &b32, 0xC0000000u, &e4m3, ieee, &code, nullptr), MXP_OK);
  MXT_EQ(code, 0xC0u);
}

void int_output_and_limits() {
  const mxp_block_format i8 = mxp_bfmt_ocp_mxint8();
  const MxVec a = from_codes(i8, {0x7F, 0x7F}, {127 + 6});
  const mxp_format acc16 = mxp_format_int(16, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  uint32_t fl = 0;
  MXT_EQ(dot_exact(a, a, acc16, mxp_rounding_saturate(), &fl), 0x7E02u);
  MXT_EQ(fl, 0u);
  const MxVec big = from_codes(i8, {0x7F, 0x7F}, {127 + 7});
  MXT_EQ(dot_exact(big, big, acc16, mxp_rounding_saturate(), &fl), 0x7FFFu);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_OVERFLOW | MXP_FLAG_INEXACT));
  MXT_EQ(dot_exact(big, big, acc16, mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_WRAP, 0)), 0xF808u);

  mxp_block_format f32 = mxp_bfmt_ocp_mxfp8_e4m3();
  f32.elem = mxp_fmt_binary32();
  f32.scale = mxp_fmt_binary16();
  MXT_EQ(mxp_block_format_check(&f32), MXP_OK);
  const MxVec w = from_codes(f32, {0x3F800000u}, {0x3C00});
  const mxp_mx_operand x = w.op();
  const mxp_format b32 = mxp_fmt_binary32();
  uint64_t code = 0;
  MXT_EQ(mxp_dot_exact(&x, &x, 1, nullptr, 0, &b32, mxp_rounding_ieee(), &code, nullptr), MXP_ERR_UNSUPPORTED);
}

struct HostCfg {
  bool acc_sat, acc_ftz, grp_ftz, daz, pz;
};

struct HostStats {
  long saturated = 0, flushed = 0, add_flushed = 0, daz = 0, zeros = 0, overflows = 0;
} stats;

bool is_subnormal(float x) { return std::fpclassify(x) == FP_SUBNORMAL; }

float host_group(double v, const HostCfg& c) {
  volatile double vv = v;
  float g = static_cast<float>(vv);
  if (c.grp_ftz && v != 0 && std::fabs(v) < 0x1p-126) {
    g = std::signbit(v) ? -0.0f : 0.0f;
    ++stats.flushed;
  }
  if (std::isinf(g)) {
    g = std::copysign(FLT_MAX, g);
    ++stats.saturated;
  }
  if (g == 0 && c.pz) g = 0.0f;
  return g;
}

float host_add(float acc, float g, const HostCfg& c) {
  if (c.daz && (is_subnormal(acc) || is_subnormal(g))) ++stats.daz;
  if (c.daz && is_subnormal(acc)) acc = std::copysign(0.0f, acc);
  if (c.daz && is_subnormal(g)) g = std::copysign(0.0f, g);
  volatile float va = acc, vg = g;
  float r = va + vg;
  const double e = static_cast<double>(acc) + static_cast<double>(g);
  if (c.acc_ftz && e != 0 && std::fabs(e) < 0x1p-126) {
    r = std::signbit(e) ? -0.0f : 0.0f;
    ++stats.add_flushed;
  }
  if (std::isinf(r) && !std::isinf(acc)) ++stats.overflows;
  if (std::isinf(r) && c.acc_sat) r = std::copysign(FLT_MAX, r);
  if (r == 0 && c.pz) r = 0.0f;
  return r;
}

uint32_t int8_code(std::mt19937& rng) {
  const uint32_t r = rng() % 8;
  return r == 0 ? 0x80u : r == 1 ? 0x7Fu : r == 2 ? 0u : rng() & 0xFFu;
}

std::pair<uint32_t, uint32_t> scale_pair(std::mt19937& rng) {
  const uint32_t kind = rng() % 3;
  if (kind == 0) return {rng() & 0xFFu, rng() & 0xFFu};
  const int t = (kind == 1 ? -146 : 106) + static_cast<int>(rng() % 24);
  const int lo = std::max(0, t - 1), hi = std::min(255, t + 254);
  const int sa = lo + static_cast<int>(rng() % static_cast<uint32_t>(hi - lo + 1));
  return {static_cast<uint32_t>(sa), static_cast<uint32_t>(t + 254 - sa)};
}

uint32_t acc_code(std::mt19937& rng) {
  const uint32_t s = (rng() & 1u) << 31, m = rng() & 0x7FFFFFu;
  switch (rng() % 12) {
    case 0:
      return s;
    case 1:
      return s | m;
    case 2:
      return s | (1u + rng() % 3) << 23 | m;
    case 3:
      return s | (252u + rng() % 3) << 23 | m;
    case 4:
      return rng() % 4 ? s | 0x7F800000u : 0x7FC00000u;
    default:
      return s | (1u + rng() % 254) << 23 | m;
  }
}

void datapath_group_rounding_vs_host() {
  std::mt19937 rng(5);
  const mxp_format b32 = mxp_fmt_binary32();
  const mxp_format int8 = mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  const mxp_format e8m0_no_nan = mxp_format_float(8, 0, 127, MXP_SPECIALS_NONE, 0, 0);
  const struct {
    mxp_round_mode mode;
    int fe;
  } modes[] = {{MXP_RND_NEAREST_EVEN, FE_TONEAREST},
               {MXP_RND_TOWARD_ZERO, FE_TOWARDZERO},
               {MXP_RND_UP, FE_UPWARD},
               {MXP_RND_DOWN, FE_DOWNWARD}};
  long dots = 0;
  for (const auto& m : modes) {
    for (unsigned bits = 0; bits < 32; ++bits) {
      const HostCfg c{(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0, (bits & 16) != 0};
      mxp_datapath dp{};
      dp.acc = b32;
      dp.acc_rounding = mxp_rounding_make(m.mode, c.acc_sat ? MXP_OVF_SATURATE : MXP_OVF_SPECIAL, c.acc_ftz);
      dp.round_groups = 1;
      dp.group_fmt = b32;
      dp.group_rounding = mxp_rounding_make(m.mode, MXP_OVF_SATURATE, c.grp_ftz);
      dp.daz = c.daz;
      if (c.pz) dp.acc_rounding.zero_sign = dp.group_rounding.zero_sign = MXP_ZERO_POSITIVE;
      for (int it = 0; it < 250; ++it) {
        const uint32_t k = rng() % 2 ? 32 : 16;
        const size_t blocks = 1 + rng() % 4, n = blocks * k;
        dp.group = k;
        MxVec a, b;
        a.bf = b.bf = mxp_block_format{int8, e8m0_no_nan, k};
        for (size_t i = 0; i < n; ++i) {
          a.ecodes.push_back(int8_code(rng));
          b.ecodes.push_back(int8_code(rng));
        }
        for (size_t j = 0; j < blocks; ++j) {
          const auto sc = scale_pair(rng);
          a.scodes.push_back(sc.first);
          b.scodes.push_back(sc.second);
        }
        a.pack();
        b.pack();
        uint32_t acc0 = acc_code(rng);
        const uint32_t cancel = rng() % 8;
        MXT_EQ(std::fesetround(m.fe), 0);
        std::vector<float> g(blocks);
        for (size_t j = 0; j < blocks; ++j) {
          double s = a.elem(j * k) * b.elem(j * k);
          for (size_t i = j * k + 1; i < (j + 1) * k; ++i) s += a.elem(i) * b.elem(i);
          g[j] = host_group(std::ldexp(s, std::ilogb(a.scale(j * k)) + std::ilogb(b.scale(j * k))), c);
        }
        if (cancel < 2) acc0 = f32_bits(-g[0]) ^ cancel;
        float acc;
        std::memcpy(&acc, &acc0, sizeof acc);
        for (size_t j = 0; j < blocks; ++j) acc = host_add(acc, g[j], c);
        std::fesetround(FE_TONEAREST);
        const uint32_t want = std::isnan(acc) ? 0x7FC00000u : f32_bits(acc);
        if (want == 0) ++stats.zeros;
        const mxp_mx_operand x = a.op(), y = b.op();
        uint64_t got = ~0ull;
        mxt::context() =
            mxt::fmt("mode=%d cfg=%u k=%u blocks=%zu acc0=0x%08x", static_cast<int>(m.mode), bits, k, blocks, acc0);
        MXT_EQ(mxp_dot_datapath(&dp, &x, &y, n, acc0, &got, nullptr), MXP_OK);
        MXT_EQ(got, static_cast<uint64_t>(want));
        ++dots;
      }
    }
  }
  std::printf(
      "group-rounding host dots: %ld (group saturations %ld, group flushes %ld, add flushes %ld, "
      "DAZ reads %ld, +0 results %ld, overflows %ld)\n",
      dots, stats.saturated, stats.flushed, stats.add_flushed, stats.daz, stats.zeros, stats.overflows);
}

void datapath_config_checks() {
  const MxVec v = from_codes(mxp_bfmt_ocp_mxfp8_e4m3(), {0x38}, {127});
  const mxp_mx_operand x = v.op();
  uint64_t got = 0;
  mxp_datapath dp{};
  dp.acc = mxp_fmt_binary32();
  dp.acc_rounding = mxp_rounding_ieee();
  dp.round_groups = 1;
  MXT_CHECK(mxp_format_check(&dp.group_fmt) != MXP_OK);
  MXT_EQ(mxp_dot_datapath(&dp, &x, &x, 1, 0, &got, nullptr), mxp_format_check(&dp.group_fmt));
  dp.group_fmt = mxp_fmt_bfloat16();
  dp.group_rounding = mxp_rounding_ieee();
  MXT_EQ(mxp_dot_datapath(&dp, &x, &x, 1, 0, &got, nullptr), MXP_OK);
  MXT_EQ(got, 0x3F800000u);
  dp.round_groups = 2;
  MXT_EQ(mxp_dot_datapath(&dp, &x, &x, 1, 0, &got, nullptr), MXP_ERR_INVALID);
  dp.round_groups = 0;
  dp.daz = 2;
  MXT_EQ(mxp_dot_datapath(&dp, &x, &x, 1, 0, &got, nullptr), MXP_ERR_INVALID);
  dp.daz = 0;
  dp.acc_rounding.zero_sign = 2;
  MXT_EQ(mxp_dot_datapath(&dp, &x, &x, 1, 0, &got, nullptr), MXP_ERR_INVALID);

  const mxp_format b32 = mxp_fmt_binary32();
  mxp_rounding pz = mxp_rounding_ieee();
  pz.zero_sign = MXP_ZERO_POSITIVE;
  const MxVec negz = from_codes(mxp_bfmt_ocp_mxfp8_e5m2(), {0x80, 0x80}, {127});
  const MxVec posz = from_codes(mxp_bfmt_ocp_mxfp8_e5m2(), {0x00, 0x00}, {127});
  MXT_EQ(dot_exact(negz, posz, b32, pz), 0x00000000u);
  MXT_EQ(dot_exact(negz, posz, b32, pz, nullptr, &b32, 0x80000000u), 0x00000000u);
}

}  // namespace

int main() {
  single_block_vs_host();
  multi_block_vs_host();
  datapath_group1_vs_fmaf();
  datapath_full_group_equals_exact();
  special_values();
  int_output_and_limits();
  datapath_group_rounding_vs_host();
  datapath_config_checks();
  mxt::context().clear();
  return mxt::report("test_dot");
}
