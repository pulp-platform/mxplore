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

#include <cmath>
#include <limits>
#include <string>

#include "harness.hpp"
#include "mxplore/mxplore.h"

namespace {

double value_of(const mxp_format& f, uint64_t code) {
  double v = -1234.5;
  MXT_EQ(mxp_to_double(&f, code, &v), MXP_OK);
  return v;
}

uint64_t enc(const mxp_format& f, double x, mxp_rounding r, uint32_t* flags = nullptr) {
  uint64_t code = ~0ull;
  uint32_t fl = 0;
  MXT_EQ(mxp_from_double(&f, x, r, &code, &fl), MXP_OK);
  if (flags) *flags = fl;
  return code;
}

void test_ocp_tables() {
  const mxp_format e2m1 = mxp_fmt_ocp_e2m1();
  const double e2m1_values[8] = {0, 0.5, 1, 1.5, 2, 3, 4, 6};
  for (unsigned c = 0; c < 8; ++c) {
    MXT_EQ(value_of(e2m1, c), e2m1_values[c]);
    MXT_EQ(value_of(e2m1, c | 8), -e2m1_values[c]);
  }
  MXT_CHECK(std::signbit(value_of(e2m1, 0x8)));

  const mxp_format e2m3 = mxp_fmt_ocp_e2m3();
  MXT_EQ(value_of(e2m3, 0x1F), 7.5);
  MXT_EQ(value_of(e2m3, 0x08), 1.0);
  MXT_EQ(value_of(e2m3, 0x07), 0.875);
  MXT_EQ(value_of(e2m3, 0x01), 0.125);
  MXT_EQ(value_of(e2m3, 0x3F), -7.5);

  const mxp_format e3m2 = mxp_fmt_ocp_e3m2();
  MXT_EQ(value_of(e3m2, 0x1F), 28.0);
  MXT_EQ(value_of(e3m2, 0x04), 0.25);
  MXT_EQ(value_of(e3m2, 0x03), 0.1875);
  MXT_EQ(value_of(e3m2, 0x01), 0.0625);

  const mxp_format e4m3 = mxp_fmt_ocp_e4m3();
  MXT_EQ(value_of(e4m3, 0x7E), 448.0);
  MXT_EQ(value_of(e4m3, 0xFE), -448.0);
  MXT_CHECK(std::isnan(value_of(e4m3, 0x7F)));
  MXT_CHECK(std::isnan(value_of(e4m3, 0xFF)));
  MXT_EQ(value_of(e4m3, 0x08), std::ldexp(1.0, -6));
  MXT_EQ(value_of(e4m3, 0x07), 0.875 * std::ldexp(1.0, -6));
  MXT_EQ(value_of(e4m3, 0x01), std::ldexp(1.0, -9));
  MXT_EQ(value_of(e4m3, 0x78), 256.0);

  const mxp_format e5m2 = mxp_fmt_ocp_e5m2();
  MXT_EQ(value_of(e5m2, 0x7B), 57344.0);
  MXT_EQ(value_of(e5m2, 0x7C), std::numeric_limits<double>::infinity());
  MXT_EQ(value_of(e5m2, 0xFC), -std::numeric_limits<double>::infinity());
  for (unsigned c : {0x7Du, 0x7Eu, 0x7Fu, 0xFDu, 0xFEu, 0xFFu}) MXT_CHECK(std::isnan(value_of(e5m2, c)));
  MXT_EQ(value_of(e5m2, 0x04), std::ldexp(1.0, -14));
  MXT_EQ(value_of(e5m2, 0x03), 0.75 * std::ldexp(1.0, -14));
  MXT_EQ(value_of(e5m2, 0x01), std::ldexp(1.0, -16));

  const mxp_format e8m0 = mxp_fmt_ocp_e8m0();
  MXT_EQ(mxp_format_width(&e8m0), 8u);
  MXT_EQ(value_of(e8m0, 0x00), std::ldexp(1.0, -127));
  MXT_EQ(value_of(e8m0, 0x7F), 1.0);
  MXT_EQ(value_of(e8m0, 0xFE), std::ldexp(1.0, 127));
  MXT_CHECK(std::isnan(value_of(e8m0, 0xFF)));
  for (unsigned c = 0; c < 255; ++c) MXT_EQ(value_of(e8m0, c), std::ldexp(1.0, static_cast<int>(c) - 127));

  const mxp_format int8 = mxp_fmt_ocp_int8();
  MXT_EQ(value_of(int8, 0x7F), 127.0 / 64);
  MXT_EQ(value_of(int8, 0x81), -127.0 / 64);
  MXT_EQ(value_of(int8, 0x01), 1.0 / 64);
  MXT_EQ(value_of(int8, 0xFF), -1.0 / 64);
  MXT_EQ(value_of(int8, 0x80), -2.0);
  MXT_EQ(value_of(int8, 0x00), 0.0);

  const mxp_format fnuz = mxp_fmt_e4m3fnuz();
  MXT_CHECK(std::isnan(value_of(fnuz, 0x80)));
  MXT_EQ(value_of(fnuz, 0x7F), 240.0);
  MXT_EQ(value_of(fnuz, 0x01), std::ldexp(1.0, -10));
  MXT_EQ(value_of(mxp_fmt_e5m2fnuz(), 0x7F), 57344.0);
  MXT_EQ(value_of(mxp_fmt_e5m2fnuz(), 0x01), std::ldexp(1.0, -17));
}

void test_props() {
  mxp_format_props p;
  const mxp_format e4m3 = mxp_fmt_ocp_e4m3();
  MXT_EQ(mxp_format_get_props(&e4m3, &p), MXP_OK);
  MXT_EQ(p.width, 8u);
  MXT_EQ(p.precision, 4u);
  MXT_EQ(p.emin, -6);
  MXT_EQ(p.emax, 8);
  MXT_EQ(p.max_value, 448.0);
  MXT_EQ(p.min_value, std::ldexp(1.0, -9));
  MXT_EQ(p.max_code, 0x7Eu);
  MXT_EQ(p.nan_code, 0x7Fu);
  MXT_CHECK(p.has_nan && !p.has_inf && p.has_neg_zero);

  const mxp_format e8m0 = mxp_fmt_ocp_e8m0();
  MXT_EQ(mxp_format_get_props(&e8m0, &p), MXP_OK);
  MXT_CHECK(!p.has_zero && p.has_nan && !p.has_inf);
  MXT_EQ(p.emin, -127);
  MXT_EQ(p.emax, 127);
  MXT_EQ(p.min_code, 0u);

  const mxp_format int8 = mxp_fmt_ocp_int8();
  MXT_EQ(mxp_format_get_props(&int8, &p), MXP_OK);
  MXT_EQ(p.emax, 0);
  MXT_EQ(p.max_value, 127.0 / 64);
  MXT_EQ(p.min_value, 1.0 / 64);

  const mxp_format b32 = mxp_fmt_binary32();
  MXT_EQ(mxp_format_get_props(&b32, &p), MXP_OK);
  MXT_EQ(p.max_value, static_cast<double>(std::numeric_limits<float>::max()));
  MXT_EQ(p.min_value, static_cast<double>(std::numeric_limits<float>::denorm_min()));
  MXT_EQ(p.nan_code, 0x7FC00000u);
}

void test_validation() {
  MXT_EQ(mxp_format_check(nullptr), MXP_ERR_NULL);
  mxp_format f = mxp_format_float(4, 0, 7, MXP_SPECIALS_IEEE, 1, 1);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_INVALID);
  f = mxp_format_float(4, 3, 7, MXP_SPECIALS_FNUZ, 1, 0);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_INVALID);
  f = mxp_format_float(0, 3, 0, MXP_SPECIALS_NONE, 1, 1);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_UNSUPPORTED);
  f = mxp_format_float(12, 3, 2047, MXP_SPECIALS_IEEE, 1, 1);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_UNSUPPORTED);
  f = mxp_format_float(8, 53, 127, MXP_SPECIALS_IEEE, 1, 1);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_UNSUPPORTED);
  f = mxp_format_float(8, 3, -2000, MXP_SPECIALS_NONE, 1, 1);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_UNSUPPORTED);
  f = mxp_format_float(1, 0, 0, MXP_SPECIALS_FN, 1, 0);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_INVALID);
  f = mxp_fmt_ocp_e4m3();
  f.int_lsb_exp = 3;
  MXT_EQ(mxp_format_check(&f), MXP_ERR_INVALID);
  f = mxp_fmt_ocp_e4m3();
  f.kind = 7;
  MXT_EQ(mxp_format_check(&f), MXP_ERR_INVALID);
  f = mxp_format_int(33, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  MXT_EQ(mxp_format_check(&f), MXP_ERR_UNSUPPORTED);
  f = mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  f.exp_bits = 2;
  MXT_EQ(mxp_format_check(&f), MXP_ERR_INVALID);
  MXT_EQ(mxp_format_check(&(f = mxp_fmt_binary64())), MXP_OK);

  const mxp_format e4m3 = mxp_fmt_ocp_e4m3();
  mxp_unpacked u;
  MXT_EQ(mxp_decode(&e4m3, 0x100, &u), MXP_ERR_INVALID);
  u.cls = MXP_CLASS_FINITE;
  u.sign = 0;
  u.exp = 0;
  u.sig = 0;
  uint64_t code;
  MXT_EQ(mxp_encode(&e4m3, u, mxp_rounding_ieee(), &code, nullptr), MXP_ERR_INVALID);
  const mxp_rounding wrap = mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_WRAP, 0);
  MXT_EQ(mxp_from_double(&e4m3, 1.0, wrap, &code, nullptr), MXP_ERR_UNSUPPORTED);
  const mxp_format sm = mxp_format_int(8, 0, 1, MXP_INT_SIGN_MAGNITUDE, 0);
  MXT_EQ(mxp_from_double(&sm, 1.0, wrap, &code, nullptr), MXP_ERR_UNSUPPORTED);
}

void test_ofp8_conversion_rules() {
  const mxp_rounding sat = mxp_rounding_saturate();
  const mxp_rounding ieee = mxp_rounding_ieee();
  const mxp_format e4m3 = mxp_fmt_ocp_e4m3();
  const mxp_format e5m2 = mxp_fmt_ocp_e5m2();
  const double inf = std::numeric_limits<double>::infinity();
  uint32_t fl = 0;

  MXT_EQ(enc(e4m3, 449, ieee), 0x7Eu);
  MXT_EQ(enc(e4m3, 464, ieee, &fl), 0x7Eu);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT));
  MXT_EQ(enc(e4m3, std::nextafter(464.0, 1e9), ieee, &fl), 0x7Fu);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_OVERFLOW));
  MXT_EQ(enc(e4m3, std::nextafter(464.0, 1e9), sat), 0x7Eu);
  MXT_EQ(enc(e4m3, -1e6, sat), 0xFEu);
  MXT_EQ(enc(e4m3, inf, sat), 0x7Eu);
  MXT_EQ(enc(e4m3, -inf, sat), 0xFEu);
  MXT_EQ(enc(e4m3, inf, ieee), 0x7Fu);
  MXT_EQ(enc(e4m3, std::nan(""), sat), 0x7Fu);
  MXT_EQ(enc(e4m3, std::ldexp(1.0, -10), ieee), 0x00u);
  MXT_EQ(enc(e4m3, -std::ldexp(1.0, -10), ieee), 0x80u);
  MXT_EQ(enc(e4m3, std::ldexp(3.0, -10), ieee), 0x02u);
  MXT_EQ(enc(e4m3, std::ldexp(3.0, -11), ieee), 0x01u);

  MXT_EQ(enc(e5m2, 61440, ieee), 0x7Cu);
  MXT_EQ(enc(e5m2, std::nextafter(61440.0, 0.0), ieee), 0x7Bu);
  MXT_EQ(enc(e5m2, 61440, sat), 0x7Bu);
  MXT_EQ(enc(e5m2, -inf, ieee), 0xFCu);
  MXT_EQ(enc(e5m2, -inf, sat), 0xFBu);
  MXT_EQ(enc(e5m2, std::nan(""), ieee), 0x7Eu);
  const mxp_rounding rtz = mxp_rounding_make(MXP_RND_TOWARD_ZERO, MXP_OVF_SPECIAL, 0);
  MXT_EQ(enc(e5m2, 1e9, rtz), 0x7Bu);
  MXT_EQ(enc(e5m2, -1e9, mxp_rounding_make(MXP_RND_UP, MXP_OVF_SPECIAL, 0)), 0xFBu);
  MXT_EQ(enc(e5m2, -1e9, mxp_rounding_make(MXP_RND_DOWN, MXP_OVF_SPECIAL, 0)), 0xFCu);
}

void test_small_formats() {
  const mxp_rounding sat = mxp_rounding_saturate();
  const mxp_format e2m1 = mxp_fmt_ocp_e2m1();
  uint32_t fl = 0;
  MXT_EQ(enc(e2m1, 0.25, sat), 0x0u);
  MXT_EQ(enc(e2m1, 0.75, sat), 0x2u);
  MXT_EQ(enc(e2m1, 2.5, sat), 0x4u);
  MXT_EQ(enc(e2m1, 5.0, sat), 0x6u);
  MXT_EQ(enc(e2m1, -5.0, sat), 0xEu);
  MXT_EQ(enc(e2m1, 7.0, sat, &fl), 0x7u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_OVERFLOW));
  MXT_EQ(enc(e2m1, -0.1, sat, &fl), 0x8u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW));
  MXT_EQ(enc(e2m1, std::nan(""), sat, &fl), 0x0u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INVALID));

  const mxp_format e8m0 = mxp_fmt_ocp_e8m0();
  const mxp_rounding ieee = mxp_rounding_ieee();
  MXT_EQ(enc(e8m0, 1.0, ieee), 0x7Fu);
  MXT_EQ(enc(e8m0, 0.75, ieee), 0x7Fu);
  MXT_EQ(enc(e8m0, 3.0, ieee), 0x81u);
  MXT_EQ(enc(e8m0, 2.9, ieee), 0x80u);
  MXT_EQ(enc(e8m0, std::ldexp(1.0, -130), ieee, &fl), 0x00u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW));
  MXT_EQ(enc(e8m0, std::ldexp(1.0, 128), ieee), 0xFFu);
  MXT_EQ(enc(e8m0, std::ldexp(1.0, 128), sat), 0xFEu);
  MXT_EQ(enc(e8m0, -1.0, ieee, &fl), 0xFFu);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_OVERFLOW));
  MXT_EQ(enc(e8m0, -1.0, sat), 0x00u);
  MXT_EQ(enc(e8m0, 0.0, ieee, &fl), 0x00u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW));

  const mxp_format int8 = mxp_fmt_ocp_int8();
  MXT_EQ(enc(int8, 1.0, sat), 0x40u);
  MXT_EQ(enc(int8, -2.0, sat, &fl), 0x81u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_OVERFLOW));
  MXT_EQ(enc(int8, 1.0 / 128, sat), 0x00u);
  MXT_EQ(enc(int8, 3.0 / 128, sat), 0x02u);
  MXT_EQ(enc(int8, -3.0 / 128, sat), 0xFEu);
  const mxp_format int8a = mxp_format_int(8, -6, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  MXT_EQ(enc(int8a, -2.0, sat, &fl), 0x80u);
  MXT_EQ(fl, 0u);

  const mxp_format i8 = mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  const mxp_rounding wrap = mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_WRAP, 0);
  MXT_EQ(enc(i8, 128, wrap, &fl), 0x80u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_OVERFLOW));
  MXT_EQ(enc(i8, 200, wrap), 0xC8u);
  MXT_EQ(enc(i8, -129, wrap), 0x7Fu);
  MXT_EQ(enc(i8, 1e30, wrap), 0x00u);
  MXT_EQ(enc(i8, -2.5, wrap), 0xFEu);

  uint64_t out = 0;
  const mxp_format b32 = mxp_fmt_binary32();
  MXT_EQ(mxp_convert(&b32, 0x43E00000u, &e2m1, sat, &out, nullptr), MXP_OK);
  MXT_EQ(out, 0x7u);
}

}  // namespace

int main() {
  MXT_EQ(std::string(mxp_version_string()), std::string(MXP_PROJECT_VERSION));
  test_ocp_tables();
  test_props();
  test_validation();
  test_ofp8_conversion_rules();
  test_small_formats();
  return mxt::report("test_format");
}
