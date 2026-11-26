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

// Golden vectors from ml_dtypes, gfloat and exact rationals, and from the MXCore golden model.

#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "harness.hpp"
#include "mxplore/mxplore.h"

namespace {

std::vector<std::string> lines_of(const char* file) {
  std::ifstream in(std::string(MXP_TEST_DATA_DIR) + "/" + file);
  MXT_CHECK(in.good());
  std::vector<std::string> out;
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line[0] != '#') out.push_back(line);
  }
  return out;
}

std::vector<uint32_t> hex_list(std::istringstream& is) {
  std::vector<uint32_t> v;
  std::string tok;
  while (is >> tok && tok != ";") v.push_back(static_cast<uint32_t>(std::stoul(tok, nullptr, 16)));
  return v;
}

bool is_nan_code(const mxp_format& f, uint64_t code) {
  mxp_unpacked u;
  return mxp_decode(&f, code, &u) == MXP_OK && u.cls == MXP_CLASS_NAN;
}

void conversions() {
  const std::map<std::string, std::pair<mxp_format, mxp_overflow_mode>> fmts = {
      {"e4m3", {mxp_fmt_ocp_e4m3(), MXP_OVF_SPECIAL}},     {"e5m2", {mxp_fmt_ocp_e5m2(), MXP_OVF_SPECIAL}},
      {"e3m2", {mxp_fmt_ocp_e3m2(), MXP_OVF_SATURATE}},    {"e2m3", {mxp_fmt_ocp_e2m3(), MXP_OVF_SATURATE}},
      {"e2m1", {mxp_fmt_ocp_e2m1(), MXP_OVF_SATURATE}},    {"e8m0", {mxp_fmt_ocp_e8m0(), MXP_OVF_SPECIAL}},
      {"e4m3fnuz", {mxp_fmt_e4m3fnuz(), MXP_OVF_SPECIAL}}, {"e5m2fnuz", {mxp_fmt_e5m2fnuz(), MXP_OVF_SPECIAL}}};
  long n = 0;
  for (const std::string& line : lines_of("conv_ml_dtypes.txt")) {
    std::istringstream is(line);
    std::string name, xs, cs;
    is >> name >> xs >> cs;
    const auto& f = fmts.at(name);
    const uint32_t xb = static_cast<uint32_t>(std::stoul(xs, nullptr, 16));
    float x;
    std::memcpy(&x, &xb, sizeof x);
    const uint64_t want = std::stoul(cs, nullptr, 16);
    uint64_t got = ~0ull;
    mxt::context() = line;
    MXT_EQ(mxp_from_double(&f.first, x, mxp_rounding_make(MXP_RND_NEAREST_EVEN, f.second, 0), &got, nullptr), MXP_OK);
    if (is_nan_code(f.first, want)) {
      MXT_CHECK(is_nan_code(f.first, got));
    } else {
      MXT_EQ(got, want);
    }
    ++n;
  }
  std::printf("ml_dtypes conversions: %ld\n", n);
}

mxp_block_format block_format(const std::string& name, bool asymmetric_int8) {
  if (name == "mxfp8_e5m2") return mxp_bfmt_ocp_mxfp8_e5m2();
  if (name == "mxfp8_e4m3") return mxp_bfmt_ocp_mxfp8_e4m3();
  if (name == "mxfp6_e3m2") return mxp_bfmt_ocp_mxfp6_e3m2();
  if (name == "mxfp6_e2m3") return mxp_bfmt_ocp_mxfp6_e2m3();
  if (name == "mxfp4_e2m1") return mxp_bfmt_ocp_mxfp4_e2m1();
  mxp_block_format bf = mxp_bfmt_ocp_mxint8();
  if (asymmetric_int8) bf.elem = mxp_format_int(8, -6, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  return bf;
}

void blocks() {
  long n = 0;
  const mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  for (const std::string& line : lines_of("block_gfloat.txt")) {
    std::istringstream is(line);
    std::string name;
    size_t k;
    is >> name >> k;
    const std::vector<uint32_t> xbits = hex_list(is);
    const std::vector<uint32_t> scale = hex_list(is);
    const std::vector<uint32_t> want = hex_list(is);
    const mxp_block_format bf = block_format(name, true);
    std::vector<float> x(k);
    std::memcpy(x.data(), xbits.data(), k * sizeof(float));
    std::vector<uint8_t> e(mxp_elem_bytes(&bf, k)), s(mxp_scale_bytes(&bf, k));
    mxt::context() = line.substr(0, 80);
    MXT_EQ(mxp_quantize_f32(&bf, &cfg, x.data(), k, e.data(), e.size(), s.data(), s.size(), nullptr), MXP_OK);
    std::vector<uint32_t> got(k);
    mxp_unpack(mxp_format_width(&bf.elem), e.data(), k, got.data());
    MXT_EQ(static_cast<uint32_t>(s[0]), scale.at(0));
    MXT_CHECK(got == want);
    ++n;
  }
  std::printf("gfloat blocks: %ld\n", n);
}

std::vector<uint8_t> pack(const mxp_format& f, const std::vector<uint32_t>& codes) {
  std::vector<uint8_t> out(mxp_packed_bytes(mxp_format_width(&f), codes.size()) + 1);
  mxp_pack(mxp_format_width(&f), codes.data(), codes.size(), out.data(), out.size());
  return out;
}

void dots() {
  long n = 0;
  const mxp_format b32 = mxp_fmt_binary32();
  for (const std::string& line : lines_of("dot_fraction.txt")) {
    std::istringstream is(line);
    std::string na, nb, sep;
    size_t len;
    is >> na >> nb >> len >> sep;
    const std::vector<uint32_t> sa = hex_list(is), ea = hex_list(is), sb = hex_list(is), eb = hex_list(is);
    const uint32_t want = hex_list(is).at(0);
    const mxp_block_format fa = block_format(na, false), fb = block_format(nb, false);
    const std::vector<uint8_t> pea = pack(fa.elem, ea), psa = pack(fa.scale, sa);
    const std::vector<uint8_t> peb = pack(fb.elem, eb), psb = pack(fb.scale, sb);
    const mxp_mx_operand a{&fa, pea.data(), psa.data()}, b{&fb, peb.data(), psb.data()};
    uint64_t got = ~0ull;
    mxt::context() = line.substr(0, 60);
    MXT_EQ(mxp_dot_exact(&a, &b, len, nullptr, 0, &b32, mxp_rounding_ieee(), &got, nullptr), MXP_OK);
    MXT_EQ(got, static_cast<uint64_t>(want));
    ++n;
  }
  std::printf("exact-rational dots: %ld\n", n);
}

mxp_format mxcore_element(const std::string& name) {
  if (name == "e5m2") return mxp_fmt_ocp_e5m2();
  if (name == "e4m3") return mxp_fmt_ocp_e4m3();
  if (name == "e3m2") return mxp_fmt_ocp_e3m2();
  if (name == "e2m3") return mxp_fmt_ocp_e2m3();
  if (name == "e2m1") return mxp_fmt_ocp_e2m1();
  MXT_CHECK(name == "int8");
  return mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0);
}

void mxcore() {
  long n = 0, zero_sign = 0;
  for (const std::string& line : lines_of("dot_mxcore_pygolden.txt")) {
    std::istringstream is(line);
    std::string mode, elem, acc, sep;
    uint32_t group, block;
    size_t len;
    is >> mode >> elem >> acc >> group >> block >> len >> sep;
    const std::vector<uint32_t> sa = hex_list(is), ea = hex_list(is), sb = hex_list(is), eb = hex_list(is);
    const uint64_t acc_in = hex_list(is).at(0), want = hex_list(is).at(0);
    const mxp_block_format bf{mxcore_element(elem), mxp_fmt_ocp_e8m0(), block};
    const std::vector<uint8_t> pea = pack(bf.elem, ea), psa = pack(bf.scale, sa);
    const std::vector<uint8_t> peb = pack(bf.elem, eb), psb = pack(bf.scale, sb);
    const mxp_mx_operand a{&bf, pea.data(), psa.data()}, b{&bf, peb.data(), psb.data()};
    mxp_datapath dp{};
    dp.acc = acc == "binary32" ? mxp_fmt_binary32() : mxp_fmt_bfloat16();
    dp.acc_rounding = mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SPECIAL, 0);
    dp.group = group;
    uint64_t got = ~0ull;
    uint32_t flags = 0;
    mxt::context() = line.substr(0, 60);
    MXT_EQ(mxp_dot_datapath(&dp, &a, &b, len, acc_in, &got, &flags), MXP_OK);
    const uint64_t sign = 1ull << (mxp_format_width(&dp.acc) - 1);
    // PyGolden keeps a zero accumulator when a block is below its alignment window; tier 2 rounds (IEEE sign).
    if (got != want && ((got | want) & ~sign) == 0 && (flags & MXP_FLAG_UNDERFLOW)) {
      ++zero_sign;
    } else {
      MXT_EQ(got, want);
    }
    ++n;
  }
  std::printf("MXCore PyGolden dots: %ld (zero-sign divergences: %ld)\n", n, zero_sign);
}

}  // namespace

int main() {
  conversions();
  blocks();
  dots();
  mxcore();
  mxt::context().clear();
  return mxt::report("test_golden");
}
