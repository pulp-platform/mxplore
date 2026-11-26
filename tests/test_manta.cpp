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

// The MANTA model against RTL vectors, its quantizer against MXplore's OCP quantizer (docs/models/manta.md).

#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "harness.hpp"
#include "manta/manta.h"

namespace {

std::vector<uint32_t> hex_values(const std::string& s, size_t digits) {
  std::vector<uint32_t> v;
  for (size_t i = 0; i + digits <= s.size(); i += digits) {
    v.push_back(static_cast<uint32_t>(std::stoul(s.substr(i, digits), nullptr, 16)));
  }
  return v;
}

std::vector<int8_t> int8s(const std::string& s) {
  std::vector<int8_t> v;
  for (uint32_t x : hex_values(s, 2)) v.push_back(static_cast<int8_t>(static_cast<uint8_t>(x)));
  return v;
}

std::vector<uint8_t> bytes(const std::string& s) {
  std::vector<uint8_t> v;
  for (uint32_t x : hex_values(s, 2)) v.push_back(static_cast<uint8_t>(x));
  return v;
}

void rtl_vectors() {
  std::ifstream in(std::string(MXP_TEST_DATA_DIR) + "/manta_rtl.txt");
  MXT_CHECK(in.good());
  long dots = 0, quants = 0;
  for (std::string line; std::getline(in, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream is(line);
    std::string kind;
    is >> kind;
    mxt::context() = line.substr(0, 100);
    if (kind == "dot") {
      std::string k, acc, a, b, sa, sb, out;
      is >> k >> acc >> a >> b >> sa >> sb >> out;
      const std::vector<int8_t> va = int8s(a), vb = int8s(b);
      const std::vector<uint8_t> vsa = bytes(sa), vsb = bytes(sb);
      uint32_t res = 0;
      MXT_EQ(mxp_manta_dot(va.data(), vb.data(), va.size(), static_cast<uint32_t>(std::stoul(k)), vsa.data(),
                           vsb.data(), static_cast<uint32_t>(std::stoul(acc, nullptr, 16)), &res),
             MXP_OK);
      MXT_EQ(mxp_manta_to_bf16(res), static_cast<uint16_t>(std::stoul(out, nullptr, 16)));
      ++dots;
    } else if (kind == "quant") {
      std::string x, q, s;
      is >> x >> q >> s;
      std::vector<uint16_t> lanes;
      for (uint32_t v : hex_values(x, 4)) lanes.push_back(static_cast<uint16_t>(v));
      const std::vector<int8_t> want = int8s(q);
      int8_t got[32];
      uint8_t scale = 0;
      MXT_EQ(mxp_manta_quantize(lanes.data(), got, &scale), MXP_OK);
      MXT_EQ(scale, static_cast<uint8_t>(std::stoul(s, nullptr, 16)));
      for (size_t i = 0; i < 32; ++i) MXT_EQ(got[i], want[i]);
      ++quants;
    }
  }
  mxt::context().clear();
  MXT_EQ(dots, 149L);
  MXT_EQ(quants, 240L);
}

void quantizer_matches_ocp() {
  const mxp_block_format bf{mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 1),
                            mxp_format_float(8, 0, 127, MXP_SPECIALS_NONE, 0, 0), 32};
  mxp_quant_cfg qc = mxp_quant_cfg_ocp();
  qc.elem = mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SATURATE, 0);
  std::mt19937_64 rng(47);
  for (int t = 0; t < 200000; ++t) {
    const int top = 1 + static_cast<int>(rng() % 254), spread = static_cast<int>(rng() % 12);
    uint16_t lanes[32];
    float x[32];
    for (int i = 0; i < 32; ++i) {
      const int e = std::max(0, top - static_cast<int>(rng() % (spread + 1)));
      lanes[i] = static_cast<uint16_t>((rng() & 1) << 15 | e << 7 | (e ? rng() & 0x7F : 0));
      const uint32_t bits = static_cast<uint32_t>(lanes[i]) << 16;
      std::memcpy(&x[i], &bits, sizeof bits);
    }
    int8_t got[32];
    uint8_t scale = 0, want[33] = {}, want_scale[2] = {};
    MXT_EQ(mxp_manta_quantize(lanes, got, &scale), MXP_OK);
    MXT_EQ(mxp_quantize_f32(&bf, &qc, x, 32, want, sizeof want, want_scale, sizeof want_scale, nullptr), MXP_OK);
    MXT_EQ(scale, want_scale[0]);
    for (int i = 0; i < 32; ++i) MXT_EQ(static_cast<uint8_t>(got[i]), want[i]);
  }
}

void dot_matches_datapath() {
  const mxp_format scale = mxp_format_float(8, 0, 127, MXP_SPECIALS_NONE, 0, 0);
  std::mt19937_64 rng(48);
  for (int t = 0; t < 20000; ++t) {
    const uint32_t k = 8u << (rng() % 4);
    const size_t blocks = 1 + rng() % 8, n = k * blocks;
    std::vector<int8_t> a(n), b(n);
    std::vector<uint8_t> sa(blocks), sb(blocks);
    for (size_t i = 0; i < n; ++i) {
      a[i] = static_cast<int8_t>(rng() % 255 - 127);
      b[i] = static_cast<int8_t>(rng() % 255 - 127);
    }
    for (size_t g = 0; g < blocks; ++g) {
      sa[g] = static_cast<uint8_t>(rng() % 256);
      sb[g] = static_cast<uint8_t>(rng() % 256);
    }
    const uint32_t acc_in = static_cast<uint32_t>(rng() % 0x7F800000u) | static_cast<uint32_t>(rng() & 1) << 31;
    uint32_t got = 0;
    MXT_EQ(mxp_manta_dot(a.data(), b.data(), n, k, sa.data(), sb.data(), acc_in, &got), MXP_OK);

    const mxp_block_format bf{mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0), scale, k};
    std::vector<uint32_t> ca(n), cb(n);
    for (size_t i = 0; i < n; ++i) {
      ca[i] = static_cast<uint8_t>(a[i]);
      cb[i] = static_cast<uint8_t>(b[i]);
    }
    std::vector<uint8_t> pa(n), pb(n);
    mxp_pack(8, ca.data(), n, pa.data(), n);
    mxp_pack(8, cb.data(), n, pb.data(), n);
    const mxp_mx_operand x{&bf, pa.data(), sa.data()}, y{&bf, pb.data(), sb.data()};
    mxp_datapath dp{};
    mxp_rounding r = mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SATURATE, 1);
    r.zero_sign = MXP_ZERO_POSITIVE;
    dp.acc = mxp_fmt_binary32();
    dp.acc_rounding = r;
    dp.group = k;
    dp.round_groups = 1;
    dp.group_fmt = mxp_fmt_binary32();
    dp.group_rounding = r;
    dp.daz = 1;
    uint64_t want = 0;
    MXT_EQ(mxp_dot_datapath(&dp, &x, &y, n, acc_in, &want, nullptr), MXP_OK);
    MXT_EQ(got, static_cast<uint32_t>(want));
  }
}

void edge_cases() {
  std::vector<int8_t> m128(64, -128);
  const uint8_t one[1] = {127};
  uint32_t r = 0;
  MXT_EQ(mxp_manta_dot(m128.data(), m128.data(), 64, 64, one, one, 0, &r), MXP_OK);
  MXT_EQ(r, 0xC9800000u);
  MXT_EQ(mxp_manta_dot(m128.data(), m128.data(), 64, 64, one, one, 0xFF800000u, &r), MXP_OK);
  MXT_EQ(r, 0xFF800000u);
  MXT_EQ(mxp_manta_dot(m128.data(), m128.data(), 64, 64, one, one, 0x7F800001u, &r), MXP_OK);
  MXT_EQ(r, 0x7FC00000u);
  MXT_EQ(mxp_manta_to_bf16(0x7F7FFFFFu), 0x7F7Fu);
  MXT_EQ(mxp_manta_to_bf16(0xFF800000u), 0xFF80u);
  MXT_EQ(mxp_manta_dot(nullptr, m128.data(), 64, 64, one, one, 0, &r), MXP_ERR_NULL);
  MXT_EQ(mxp_manta_dot(m128.data(), m128.data(), 64, 7, one, one, 0, &r), MXP_ERR_INVALID);
  MXT_EQ(mxp_manta_dot(m128.data(), m128.data(), 60, 64, one, one, 0, &r), MXP_ERR_INVALID);
  MXT_EQ(mxp_manta_quantize(nullptr, nullptr, nullptr), MXP_ERR_NULL);
}

}  // namespace

int main() {
  rtl_vectors();
  quantizer_matches_ocp();
  dot_matches_datapath();
  edge_cases();
  return mxt::report("test_manta");
}
