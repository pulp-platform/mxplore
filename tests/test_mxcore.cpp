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

// The MXCore model against RTL vectors and the MXCore golden model (docs/models/mxcore.md).

#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "harness.hpp"
#include "mxcore/mxcore.h"

namespace {

uint32_t hex(const std::string& s) { return static_cast<uint32_t>(std::stoul(s, nullptr, 16)); }

std::vector<uint32_t> hex_values(const std::string& s, size_t digits) {
  std::vector<uint32_t> v;
  for (size_t i = 0; i + digits <= s.size(); i += digits) v.push_back(hex(s.substr(i, digits)));
  return v;
}

void dotp(const std::string& src, std::istringstream& is) {
  const std::map<std::string, mxp_mxcore_src> srcs = {
      {"fp8", MXP_MXCORE_FP8}, {"fp8alt", MXP_MXCORE_FP8ALT}, {"fp4", MXP_MXCORE_FP4}};
  const std::map<std::string, mxp_round_mode> modes = {{"rne", MXP_RND_NEAREST_EVEN}, {"rtz", MXP_RND_TOWARD_ZERO},
                                                       {"rdn", MXP_RND_DOWN},         {"rup", MXP_RND_UP},
                                                       {"rmm", MXP_RND_NEAREST_AWAY}, {"rod", MXP_RND_ODD}};
  std::string rm, sa, sb, acc, a, b, res;
  is >> rm >> sa >> sb >> acc >> a >> b >> res;
  const size_t digits = src == "fp4" ? 1 : 2;
  const std::vector<uint32_t> ea = hex_values(a, digits), eb = hex_values(b, digits);
  MXT_EQ(ea.size(), src == "fp4" ? size_t{64} : size_t{32});
  MXT_EQ(eb.size(), ea.size());
  uint32_t got = 0;
  MXT_EQ(mxp_mxcore_dotp(srcs.at(src), modes.at(rm), ea.data(), eb.data(), static_cast<uint8_t>(hex(sa)),
                         static_cast<uint8_t>(hex(sb)), hex(acc), &got),
         MXP_OK);
  MXT_EQ(got, hex(res));
}

void quant(std::istringstream& is) {
  const std::map<std::string, mxp_mxcore_out> fmts = {
      {"e5m2", MXP_MXCORE_OUT_E5M2}, {"e4m3", MXP_MXCORE_OUT_E4M3}, {"e2m1", MXP_MXCORE_OUT_E2M1}};
  std::string fmt, x, sc, el, bf;
  int poison = 0;
  is >> fmt >> poison >> x >> sc >> el >> bf;
  const std::vector<uint32_t> in = hex_values(x, 8), want = hex_values(el, 2), want16 = hex_values(bf, 4);
  MXT_EQ(in.size(), size_t{32});
  MXT_EQ(want.size(), size_t{32});
  MXT_EQ(want16.size(), size_t{32});
  uint8_t elems[32] = {}, scale = 0;
  MXT_EQ(mxp_mxcore_quantize(fmts.at(fmt), poison, in.data(), elems, &scale), MXP_OK);
  MXT_EQ(static_cast<uint32_t>(scale), hex(sc));
  for (size_t i = 0; i < 32 && i < in.size(); ++i) {
    MXT_EQ(static_cast<uint32_t>(elems[i]), want[i]);
    MXT_EQ(static_cast<uint32_t>(mxp_mxcore_to_bf16(in[i])), want16[i]);
  }
}

void rtl_vectors() {
  std::ifstream in(std::string(MXP_TEST_DATA_DIR) + "/mxcore_rtl.txt");
  MXT_CHECK(in.good());
  long ops = 0, blocks = 0;
  for (std::string line; std::getline(in, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream is(line);
    std::string kind;
    is >> kind;
    mxt::context() = line.substr(0, 120);
    if (kind == "quant") {
      quant(is);
      ++blocks;
    } else {
      dotp(kind, is);
      ++ops;
    }
  }
  mxt::context().clear();
  MXT_EQ(ops, 2000L);
  MXT_EQ(blocks, 300L);
}

void pygolden() {
  std::ifstream in(std::string(MXP_TEST_DATA_DIR) + "/dot_mxcore_pygolden.txt");
  MXT_CHECK(in.good());
  long n = 0;
  for (std::string line; std::getline(in, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream head(line);
    std::string mode, elem, acc;
    size_t group = 0, block = 0, len = 0;
    head >> mode >> elem >> acc >> group >> block >> len;
    const bool fp4 = elem == "e2m1";
    const size_t per_op = fp4 ? 64 : 32;
    if (acc != "binary32" || group != per_op || block != per_op || (!fp4 && elem != "e5m2" && elem != "e4m3")) continue;
    std::vector<std::vector<uint32_t>> f;
    std::istringstream rest(line.substr(line.find(';') + 1));
    for (std::string field; std::getline(rest, field, ';');) {
      std::istringstream fs(field);
      f.emplace_back();
      for (std::string tok; fs >> tok;) f.back().push_back(hex(tok));
    }
    mxt::context() = line.substr(0, 60);
    MXT_EQ(f.size(), size_t{6});
    MXT_EQ(len % per_op, size_t{0});
    if (f.size() != 6 || f[1].size() != len || f[3].size() != len || f[0].size() * per_op != len) continue;
    const mxp_mxcore_src src = fp4 ? MXP_MXCORE_FP4 : elem == "e5m2" ? MXP_MXCORE_FP8 : MXP_MXCORE_FP8ALT;
    uint32_t r = f[4].at(0);
    for (size_t k = 0; k < len / per_op; ++k) {
      MXT_EQ(mxp_mxcore_dotp(src, MXP_RND_NEAREST_EVEN, &f[1][k * per_op], &f[3][k * per_op],
                             static_cast<uint8_t>(f[0][k]), static_cast<uint8_t>(f[2][k]), r, &r),
             MXP_OK);
    }
    MXT_EQ(r, f[5].at(0));
    ++n;
  }
  mxt::context().clear();
  MXT_EQ(n, 51L);
}

void api() {
  uint32_t a[64] = {}, b[64] = {}, r = 0;
  const mxp_round_mode rne = MXP_RND_NEAREST_EVEN;
  MXT_EQ(mxp_mxcore_dotp(MXP_MXCORE_FP8, rne, nullptr, b, 127, 127, 0, &r), MXP_ERR_NULL);
  MXT_EQ(mxp_mxcore_dotp(MXP_MXCORE_FP8, rne, a, b, 127, 127, 0, nullptr), MXP_ERR_NULL);
  MXT_EQ(mxp_mxcore_dotp(static_cast<mxp_mxcore_src>(3), rne, a, b, 127, 127, 0, &r), MXP_ERR_INVALID);
  MXT_EQ(mxp_mxcore_dotp(MXP_MXCORE_FP8, static_cast<mxp_round_mode>(6), a, b, 127, 127, 0, &r), MXP_ERR_INVALID);
  MXT_EQ(mxp_mxcore_dotp(MXP_MXCORE_FP4, rne, a, b, 127, 127, 0x80000000u, &r), MXP_OK);
  MXT_EQ(r, 0x80000000u);
  a[63] = 0x10;
  MXT_CHECK(mxp_mxcore_dotp(MXP_MXCORE_FP4, rne, a, b, 127, 127, 0, &r) != MXP_OK);
  a[63] = 0;
  a[31] = 0x100;
  MXT_CHECK(mxp_mxcore_dotp(MXP_MXCORE_FP8, rne, a, b, 127, 127, 0, &r) != MXP_OK);
  uint8_t e[32] = {}, s = 0;
  MXT_EQ(mxp_mxcore_quantize(MXP_MXCORE_OUT_E4M3, 0, nullptr, e, &s), MXP_ERR_NULL);
  MXT_EQ(mxp_mxcore_quantize(MXP_MXCORE_OUT_E4M3, 0, b, e, nullptr), MXP_ERR_NULL);
  MXT_EQ(mxp_mxcore_quantize(static_cast<mxp_mxcore_out>(3), 0, b, e, &s), MXP_ERR_INVALID);
  MXT_EQ(mxp_mxcore_to_bf16(0x3F808000u), uint16_t{0x3F80});
  MXT_EQ(mxp_mxcore_to_bf16(0x3F818000u), uint16_t{0x3F82});
  MXT_EQ(mxp_mxcore_to_bf16(0x7F7FFFFFu), uint16_t{0x7F80});
  MXT_EQ(mxp_mxcore_to_bf16(0xFFA00000u), uint16_t{0xFFC0});
}

}  // namespace

int main() {
  rtl_vectors();
  pygolden();
  api();
  return mxt::report("test_mxcore");
}
