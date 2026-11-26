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
#include <random>
#include <vector>

#include "harness.hpp"
#include "mxplore/block.h"

namespace {

std::vector<uint32_t> unpack(unsigned width, const std::vector<uint8_t>& bytes, size_t n) {
  std::vector<uint32_t> codes(n);
  MXT_EQ(mxp_unpack(width, bytes.data(), n, codes.data()), MXP_OK);
  return codes;
}

struct Quantized {
  std::vector<uint32_t> elems;
  std::vector<uint32_t> scales;
  uint32_t flags = 0;
};

Quantized quantize(const mxp_block_format& bf, const mxp_quant_cfg& cfg, const std::vector<double>& x) {
  std::vector<uint8_t> e(mxp_elem_bytes(&bf, x.size()) + 1), s(mxp_scale_bytes(&bf, x.size()) + 1);
  Quantized q;
  MXT_EQ(mxp_quantize_f64(&bf, &cfg, x.data(), x.size(), e.data(), e.size(), s.data(), s.size(), &q.flags), MXP_OK);
  q.elems = unpack(mxp_format_width(&bf.elem), e, x.size());
  q.scales = unpack(mxp_format_width(&bf.scale), s, mxp_block_count(&bf, x.size()));
  return q;
}

uint64_t scale_for(const mxp_block_format& bf, mxp_scale_rule rule, double amax, uint32_t* fl = nullptr) {
  mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  cfg.scale_rule = static_cast<uint8_t>(rule);
  uint64_t code = ~0ull;
  uint32_t f = 0;
  MXT_EQ(mxp_select_scale(&bf, &cfg, amax, &code, &f), MXP_OK);
  if (fl) *fl = f;
  return code;
}

void test_packing() {
  std::vector<uint8_t> out(4, 0xEE);
  const uint32_t c4[] = {1, 2, 3};
  MXT_EQ(mxp_pack(4, c4, 3, out.data(), out.size()), MXP_OK);
  MXT_EQ(out[0], 0x21);
  MXT_EQ(out[1], 0x03);
  MXT_EQ(out[2], 0xEE);
  const uint32_t c6[] = {0x3F, 0x00, 0x15, 0x2A};
  MXT_EQ(mxp_pack(6, c6, 4, out.data(), out.size()), MXP_OK);
  MXT_EQ(out[0], 0x3F);
  MXT_EQ(out[1], 0x50);
  MXT_EQ(out[2], 0xA9);
  const uint32_t bad[] = {0x10};
  MXT_EQ(mxp_pack(4, bad, 1, out.data(), out.size()), MXP_ERR_INVALID);
  MXT_EQ(mxp_packed_bytes(6, 4), static_cast<size_t>(3));
  MXT_EQ(mxp_packed_bytes(4, 3), static_cast<size_t>(2));
  MXT_EQ(mxp_packed_bytes(1, 9), static_cast<size_t>(2));
  MXT_EQ(mxp_packed_bytes(32, 3), static_cast<size_t>(12));

  std::mt19937 rng(7);
  for (unsigned w = 1; w <= 32; ++w) {
    for (size_t n = 0; n < 70; n += 7) {
      std::vector<uint32_t> codes(n);
      for (auto& c : codes) c = static_cast<uint32_t>(rng() & (w == 32 ? ~0u : (1u << w) - 1));
      std::vector<uint8_t> bytes(mxp_packed_bytes(w, n) + 1, 0xFF);
      MXT_EQ(mxp_pack(w, codes.data(), n, bytes.data(), bytes.size()), MXP_OK);
      MXT_EQ(bytes.back(), 0xFF);
      const size_t bits = n * w;
      if (bits % 8) MXT_EQ(bytes[bits / 8] >> (bits % 8), 0);
      MXT_CHECK(unpack(w, bytes, n) == codes);
    }
  }
}

void test_scale_rules() {
  const mxp_block_format fp8 = mxp_bfmt_ocp_mxfp8_e4m3();
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP, 448), 127u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP, 500), 127u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP, 1000), 128u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP, 255.9), 126u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP, std::ldexp(1.0, -140)), 0u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP, 0.0), 0u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP_EXPADJ, 500), 128u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP_EXPADJ, 464), 127u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP_EXPADJ, 465), 128u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_OCP_EXPADJ, 511.9), 128u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_NO_CLIP, 448), 127u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_NO_CLIP, 449), 128u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_NEAREST, 448 * 1.4), 127u);
  MXT_EQ(scale_for(fp8, MXP_SCALE_NEAREST, 448 * 1.5), 128u);

  const mxp_block_format int8 = mxp_bfmt_ocp_mxint8();
  MXT_EQ(scale_for(int8, MXP_SCALE_OCP, 1.0), 127u);
  MXT_EQ(scale_for(int8, MXP_SCALE_OCP, 3.99), 128u);
  MXT_EQ(scale_for(int8, MXP_SCALE_OCP_EXPADJ, 3.99), 129u);
  MXT_EQ(scale_for(int8, MXP_SCALE_OCP_EXPADJ, 3.96), 128u);

  const mxp_block_format fp4 = mxp_bfmt_ocp_mxfp4_e2m1();
  MXT_EQ(scale_for(fp4, MXP_SCALE_OCP, 6), 127u);
  MXT_EQ(scale_for(fp4, MXP_SCALE_OCP, 7), 127u);
  MXT_EQ(scale_for(fp4, MXP_SCALE_OCP_EXPADJ, 7), 128u);
  MXT_EQ(scale_for(fp4, MXP_SCALE_OCP_EXPADJ, 6.9), 127u);

  mxp_block_format big = fp8;
  uint32_t fl = 0;
  MXT_EQ(scale_for(big, MXP_SCALE_OCP, std::ldexp(1.0, 200), &fl), 254u);
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_OVERFLOW));
  mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  cfg.scale_overflow = MXP_OVF_SPECIAL;
  uint64_t code = 0;
  MXT_EQ(mxp_select_scale(&big, &cfg, std::ldexp(1.0, 200), &code, nullptr), MXP_OK);
  MXT_EQ(code, 255u);
  MXT_EQ(mxp_select_scale(&big, &cfg, -1.0, &code, nullptr), MXP_ERR_INVALID);
  MXT_EQ(mxp_select_scale(&big, &cfg, std::numeric_limits<double>::infinity(), &code, nullptr), MXP_ERR_INVALID);
}

void test_quantize_fp4() {
  const mxp_block_format bf = mxp_bfmt_ocp_mxfp4_e2m1();
  std::vector<double> x(32, 0.0);
  const double v[] = {6, 0.25, 0.75, 5, -5, 2.5, -0.0, -0.1, 1.5, 3.25};
  for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) x[i] = v[i];
  const Quantized q = quantize(bf, mxp_quant_cfg_ocp(), x);
  MXT_EQ(q.scales[0], 127u);
  const uint32_t want[] = {0x7, 0x0, 0x2, 0x6, 0xE, 0x4, 0x8, 0x8, 0x3, 0x5};
  for (size_t i = 0; i < sizeof want / sizeof want[0]; ++i) {
    mxt::context() = mxt::fmt("i=%zu", i);
    MXT_EQ(q.elems[i], want[i]);
  }
  mxt::context().clear();
  MXT_EQ(q.flags, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW));

  x[0] = 7;
  const Quantized sat = quantize(bf, mxp_quant_cfg_ocp(), x);
  MXT_EQ(sat.elems[0], 0x7u);
  MXT_EQ(sat.flags & MXP_FLAG_OVERFLOW, static_cast<uint32_t>(MXP_FLAG_OVERFLOW));

  std::vector<double> tiny(32, std::ldexp(1.0, -140));
  const Quantized u = quantize(bf, mxp_quant_cfg_ocp(), tiny);
  MXT_EQ(u.scales[0], 0u);
  MXT_EQ(u.elems[5], 0u);
  MXT_EQ(u.flags, static_cast<uint32_t>(MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW));
}

void test_nonfinite_blocks() {
  const mxp_block_format bf = mxp_bfmt_ocp_mxfp8_e5m2();
  std::vector<double> x(40, 1.0);
  x[3] = std::nan("");
  x[35] = -std::numeric_limits<double>::infinity();
  const Quantized q = quantize(bf, mxp_quant_cfg_ocp(), x);
  MXT_EQ(q.scales[0], 0xFFu);
  MXT_EQ(q.scales[1], 0xFFu);
  MXT_EQ(q.elems[0], 0u);
  MXT_EQ(q.elems[39], 0u);

  mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  cfg.nonfinite = MXP_NONFINITE_ELEMENTWISE;
  cfg.elem = mxp_rounding_ieee();
  const Quantized e = quantize(bf, cfg, x);
  MXT_EQ(e.scales[0], 0xFFu);
  MXT_EQ(e.scales[1], 127u - 15u);
  MXT_EQ(e.elems[35], 0xFCu);
  MXT_EQ(e.elems[36], 0x78u);

  std::vector<double> zeros(32, 0.0);
  zeros[1] = -0.0;
  const Quantized z = quantize(mxp_bfmt_ocp_mxfp4_e2m1(), mxp_quant_cfg_ocp(), zeros);
  MXT_EQ(z.scales[0], 0u);
  MXT_EQ(z.elems[0], 0u);
  MXT_EQ(z.elems[1], 0x8u);
  MXT_EQ(z.flags, 0u);

  std::vector<double> huge(32, std::ldexp(1.0, 200));
  const Quantized h = quantize(mxp_bfmt_ocp_mxfp8_e4m3(), mxp_quant_cfg_ocp(), huge);
  MXT_EQ(h.scales[0], 254u);
  MXT_EQ(h.elems[0], 0x7Eu);
  MXT_EQ(h.flags & MXP_FLAG_OVERFLOW, static_cast<uint32_t>(MXP_FLAG_OVERFLOW));
}

void test_non_pow2_scale() {
  mxp_block_format bf;
  bf.elem = mxp_fmt_ocp_e2m1();
  bf.scale = mxp_fmt_ocp_e4m3();
  bf.block_size = 16;
  MXT_EQ(mxp_block_format_check(&bf), MXP_OK);
  mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  cfg.scale_rule = MXP_SCALE_NEAREST;
  std::vector<double> x(16, 0.0);
  const double v[] = {7.5, 1.0, 0.9375, 0.625, -0.7};
  for (size_t i = 0; i < 5; ++i) x[i] = v[i];
  const Quantized q = quantize(bf, cfg, x);
  MXT_EQ(q.scales[0], 0x3Au);
  const uint32_t want[] = {0x7, 0x2, 0x2, 0x1, 0x9};
  for (size_t i = 0; i < 5; ++i) MXT_EQ(q.elems[i], want[i]);

  cfg.scale_rule = MXP_SCALE_NO_CLIP;
  x[0] = 7.8;
  const Quantized nc = quantize(bf, cfg, x);
  MXT_EQ(nc.scales[0], 0x3Bu);
  MXT_EQ(nc.elems[0], 0x7u);
  MXT_EQ(nc.flags & MXP_FLAG_OVERFLOW, 0u);
}

void test_round_trip() {
  const mxp_block_format formats[] = {mxp_bfmt_ocp_mxfp8_e5m2(), mxp_bfmt_ocp_mxfp8_e4m3(), mxp_bfmt_ocp_mxfp6_e3m2(),
                                      mxp_bfmt_ocp_mxfp6_e2m3(), mxp_bfmt_ocp_mxfp4_e2m1(), mxp_bfmt_ocp_mxint8()};
  std::mt19937 rng(11);
  for (const mxp_block_format& bf : formats) {
    const unsigned ew = mxp_format_width(&bf.elem);
    mxp_format_props props;
    mxp_format_get_props(&bf.elem, &props);
    const size_t n = 32 * 5 + 7;
    std::vector<uint32_t> codes(n), scales(mxp_block_count(&bf, n));
    for (size_t i = 0; i < n; ++i) {
      uint32_t c;
      mxp_unpacked u;
      do {
        c = rng() & ((1u << ew) - 1);
        mxp_decode(&bf.elem, c, &u);
      } while (u.cls >= MXP_CLASS_INF || (bf.elem.kind == MXP_KIND_INT && c == 0x80));
      codes[i] = i % 32 == 0 ? static_cast<uint32_t>(props.max_code) : c;
    }
    for (auto& s : scales) s = 100 + rng() % 50;
    std::vector<uint8_t> e(mxp_elem_bytes(&bf, n)), s(mxp_scale_bytes(&bf, n));
    mxp_pack(ew, codes.data(), n, e.data(), e.size());
    mxp_pack(8, scales.data(), scales.size(), s.data(), s.size());
    std::vector<double> vals(n);
    std::vector<float> vals32(n);
    uint32_t fl = 0;
    MXT_EQ(mxp_dequantize_f64(&bf, e.data(), s.data(), n, vals.data(), &fl), MXP_OK);
    MXT_EQ(fl, 0u);
    MXT_EQ(mxp_dequantize_f32(&bf, e.data(), s.data(), n, vals32.data(), &fl), MXP_OK);
    for (size_t i = 0; i < n; ++i) MXT_EQ(static_cast<double>(vals32[i]), vals[i]);
    const Quantized q = quantize(bf, mxp_quant_cfg_ocp(), vals);
    MXT_CHECK(q.scales == scales);
    MXT_CHECK(q.elems == codes);
    MXT_EQ(q.flags, 0u);
    std::vector<uint8_t> e32(e.size()), s32(s.size());
    const mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
    MXT_EQ(mxp_quantize_f32(&bf, &cfg, vals32.data(), n, e32.data(), e32.size(), s32.data(), s32.size(), nullptr),
           MXP_OK);
    MXT_CHECK(e32 == e);
    MXT_CHECK(s32 == s);
  }
}

void test_dequantize_specials() {
  const mxp_block_format bf = mxp_bfmt_ocp_mxfp8_e5m2();
  const uint32_t codes[4] = {0x7C, 0xFC, 0x7B, 0x01};
  std::vector<uint8_t> e(4), s(2);
  mxp_pack(8, codes, 4, e.data(), e.size());
  const uint32_t sc[1] = {254};
  mxp_pack(8, sc, 1, s.data(), s.size());
  float out[4];
  double out64[4];
  uint32_t fl = 0;
  MXT_EQ(mxp_dequantize_f32(&bf, e.data(), s.data(), 4, out, &fl), MXP_OK);
  MXT_EQ(static_cast<double>(out[0]), std::numeric_limits<double>::infinity());
  MXT_EQ(static_cast<double>(out[1]), -std::numeric_limits<double>::infinity());
  MXT_EQ(static_cast<double>(out[2]), std::numeric_limits<double>::infinity());
  MXT_EQ(static_cast<double>(out[3]), std::ldexp(1.0, 127 - 16));
  MXT_EQ(fl, static_cast<uint32_t>(MXP_FLAG_OVERFLOW | MXP_FLAG_INEXACT));
  MXT_EQ(mxp_dequantize_f64(&bf, e.data(), s.data(), 4, out64, nullptr), MXP_OK);
  MXT_EQ(out64[2], 57344.0 * std::ldexp(1.0, 127));
  const uint32_t nan_scale[1] = {255};
  mxp_pack(8, nan_scale, 1, s.data(), s.size());
  MXT_EQ(mxp_dequantize_f64(&bf, e.data(), s.data(), 4, out64, nullptr), MXP_OK);
  for (double d : out64) MXT_CHECK(std::isnan(d));
}

void test_validation() {
  mxp_block_format bf = mxp_bfmt_ocp_mxfp8_e4m3();
  bf.block_size = 0;
  MXT_EQ(mxp_block_format_check(&bf), MXP_ERR_INVALID);
  bf = mxp_bfmt_ocp_mxfp8_e4m3();
  bf.elem = mxp_fmt_binary64();
  MXT_EQ(mxp_block_format_check(&bf), MXP_ERR_UNSUPPORTED);
  bf.elem = mxp_format_float(6, 24, 31, MXP_SPECIALS_IEEE, 1, 1);
  MXT_EQ(mxp_block_format_check(&bf), MXP_ERR_UNSUPPORTED);
  bf = mxp_bfmt_ocp_mxint8();
  mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  cfg.elem = mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_WRAP, 0);
  double x = 1;
  uint8_t e, s;
  MXT_EQ(mxp_quantize_f64(&bf, &cfg, &x, 1, &e, 1, &s, 1, nullptr), MXP_ERR_UNSUPPORTED);
  cfg = mxp_quant_cfg_ocp();
  cfg.scale_rule = 9;
  MXT_EQ(mxp_quantize_f64(&bf, &cfg, &x, 1, &e, 1, &s, 1, nullptr), MXP_ERR_INVALID);
  MXT_EQ(mxp_quantize_f64(&bf, nullptr, &x, 1, &e, 1, &s, 1, nullptr), MXP_ERR_NULL);
  cfg = mxp_quant_cfg_ocp();
  std::vector<double> xs(33, 1.0);
  std::vector<uint8_t> eb(33), sb(2);
  MXT_EQ(mxp_quantize_f64(&bf, &cfg, xs.data(), 33, eb.data(), 32, sb.data(), 2, nullptr), MXP_ERR_BUFFER);
  MXT_EQ(mxp_quantize_f64(&bf, &cfg, xs.data(), 33, eb.data(), 33, sb.data(), 1, nullptr), MXP_ERR_BUFFER);
  MXT_EQ(mxp_quantize_f64(&bf, &cfg, xs.data(), 33, eb.data(), 33, sb.data(), 2, nullptr), MXP_OK);
  const uint32_t six[3] = {1, 2, 3};
  MXT_EQ(mxp_pack(6, six, 3, eb.data(), 2), MXP_ERR_BUFFER);
  MXT_EQ(mxp_pack(6, six, 3, eb.data(), 3), MXP_OK);
}

}  // namespace

int main() {
  test_packing();
  test_scale_rules();
  test_quantize_fp4();
  test_nonfinite_blocks();
  test_non_pow2_scale();
  test_round_trip();
  test_dequantize_specials();
  test_validation();
  return mxt::report("test_block");
}
