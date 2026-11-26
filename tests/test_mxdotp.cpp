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

// The cvfpu MXDOTP model against vectors from RTL simulation (docs/models/mxdotp.md).

#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "harness.hpp"
#include "mxdotp/mxdotp.h"

namespace {

uint32_t hex(const std::string& s) { return static_cast<uint32_t>(std::stoul(s, nullptr, 16)); }

std::vector<uint32_t> codes(const std::string& s) {
  std::vector<uint32_t> v;
  std::istringstream is(s);
  for (std::string tok; std::getline(is, tok, ',');) v.push_back(hex(tok));
  return v;
}

void rtl_vectors() {
  const std::map<std::string, mxp_mxdotp_src> srcs = {{"fp8", MXP_MXDOTP_FP8}, {"fp8alt", MXP_MXDOTP_FP8ALT},
                                                      {"fp6", MXP_MXDOTP_FP6}, {"fp6alt", MXP_MXDOTP_FP6ALT},
                                                      {"fp4", MXP_MXDOTP_FP4}, {"int8", MXP_MXDOTP_INT8}};
  const std::map<std::string, mxp_round_mode> modes = {{"rne", MXP_RND_NEAREST_EVEN}, {"rtz", MXP_RND_TOWARD_ZERO},
                                                       {"rdn", MXP_RND_DOWN},         {"rup", MXP_RND_UP},
                                                       {"rmm", MXP_RND_NEAREST_AWAY}, {"rod", MXP_RND_ODD}};
  std::ifstream in(std::string(MXP_TEST_DATA_DIR) + "/mxdotp_rtl.txt");
  MXT_CHECK(in.good());
  long n = 0;
  for (std::string line; std::getline(in, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream is(line);
    std::string src, dst, rm, sa, sb, acc, a, b, res, fl;
    is >> src >> dst >> rm >> sa >> sb >> acc >> a >> b >> res >> fl;
    const std::vector<uint32_t> ea = codes(a), eb = codes(b);
    uint32_t got = 0, flags = 0;
    mxt::context() = line;
    MXT_EQ(
        mxp_mxdotp(srcs.at(src), dst == "bf16" ? MXP_MXDOTP_BF16 : MXP_MXDOTP_FP32, modes.at(rm), ea.data(), eb.data(),
                   ea.size(), static_cast<uint8_t>(hex(sa)), static_cast<uint8_t>(hex(sb)), hex(acc), &got, &flags),
        MXP_OK);
    MXT_EQ(got, hex(res));
    MXT_EQ(flags, hex(fl));
    ++n;
  }
  mxt::context().clear();
  MXT_EQ(n, 4000L);
}

void api() {
  const uint32_t a[17] = {}, b[17] = {}, big[1] = {0x100};
  uint32_t r = 0;
  const mxp_round_mode rne = MXP_RND_NEAREST_EVEN;
  MXT_EQ(mxp_mxdotp(MXP_MXDOTP_FP8, MXP_MXDOTP_FP32, rne, nullptr, b, 1, 127, 127, 0, &r, nullptr), MXP_ERR_NULL);
  MXT_EQ(mxp_mxdotp(MXP_MXDOTP_FP8, MXP_MXDOTP_FP32, rne, a, b, 1, 127, 127, 0, nullptr, nullptr), MXP_ERR_NULL);
  MXT_EQ(mxp_mxdotp(MXP_MXDOTP_FP8, MXP_MXDOTP_FP32, rne, a, b, 0, 127, 127, 0, &r, nullptr), MXP_ERR_INVALID);
  MXT_EQ(mxp_mxdotp(MXP_MXDOTP_FP8, MXP_MXDOTP_FP32, rne, a, b, 17, 127, 127, 0, &r, nullptr), MXP_ERR_INVALID);
  MXT_EQ(mxp_mxdotp(static_cast<mxp_mxdotp_src>(6), MXP_MXDOTP_FP32, rne, a, b, 1, 127, 127, 0, &r, nullptr),
         MXP_ERR_INVALID);
  MXT_EQ(mxp_mxdotp(MXP_MXDOTP_FP8, static_cast<mxp_mxdotp_dst>(2), rne, a, b, 1, 127, 127, 0, &r, nullptr),
         MXP_ERR_INVALID);
  MXT_EQ(mxp_mxdotp(MXP_MXDOTP_FP8, MXP_MXDOTP_FP32, static_cast<mxp_round_mode>(6), a, b, 1, 127, 127, 0, &r, nullptr),
         MXP_ERR_INVALID);
  MXT_CHECK(mxp_mxdotp(MXP_MXDOTP_FP8, MXP_MXDOTP_FP32, rne, big, b, 1, 127, 127, 0, &r, nullptr) != MXP_OK);
  MXT_EQ(mxp_mxdotp(MXP_MXDOTP_FP4, MXP_MXDOTP_BF16, rne, a, b, 16, 127, 127, 0x8000, &r, nullptr), MXP_OK);
  MXT_EQ(r, 0x8000u);
}

}  // namespace

int main() {
  rtl_vectors();
  api();
  return mxt::report("test_mxdotp");
}
