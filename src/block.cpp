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

#include "block.hpp"

#include <cmath>
#include <cstring>

#if defined(__FAST_MATH__)
#error "MXplore must not be compiled with -ffast-math"
#endif

namespace mxp {
namespace {

mxp_status check_quant_cfg(const BlockInfo& bi, const mxp_quant_cfg& cfg) {
  if (cfg.scale_rule > MXP_SCALE_NEAREST || cfg.nonfinite > MXP_NONFINITE_ELEMENTWISE) {
    return MXP_ERR_INVALID;
  }
  if (cfg.scale_overflow != MXP_OVF_SATURATE && cfg.scale_overflow != MXP_OVF_SPECIAL) {
    return MXP_ERR_INVALID;
  }
  if (cfg.elem.overflow == MXP_OVF_WRAP) return MXP_ERR_UNSUPPORTED;
  return check_rounding(bi.e, cfg.elem);
}

uint64_t min_positive_code(const Info& in) { return (in.is_float && !in.f.subnormals) ? 0 : 1; }

int top_exp(const Value& v) { return v.exp + bitlen(v.sig) - 1; }

// Exact quotient (nsig*2^nexp)/(dsig*2^dexp); dsig has at most 24 bits.
SigBits divide(uint64_t nsig, int nexp, uint64_t dsig, int dexp) {
  if ((dsig & (dsig - 1)) == 0) return SigBits{nsig, nexp - dexp - (bitlen(dsig) - 1), false};
  const int s = 64 - bitlen(nsig);
  const uint64_t n = nsig << s;
  return SigBits{n / dsig, nexp - s - dexp, (n % dsig) != 0};
}

uint64_t pow2_scale(const Info& s, int x, bool& overflow) {
  const uint64_t min_code = min_positive_code(s);
  if (x < top_exp(decode(s, min_code))) return min_code;
  uint32_t fl = 0;
  const uint64_t code = round_finite(s, false, SigBits{1, x, false}, mxp_rounding_saturate(), fl);
  overflow = (fl & MXP_FLAG_OVERFLOW) != 0;
  return code;
}

bool element_saturates(const BlockInfo& bi, const mxp_rounding& r, const Value& amax, int x) {
  uint32_t fl = 0;
  mxp_rounding sat = r;
  sat.overflow = MXP_OVF_SATURATE;
  round_finite(bi.e, false, SigBits{amax.sig, amax.exp - x, false}, sat, fl);
  return (fl & MXP_FLAG_OVERFLOW) != 0;
}

uint64_t select_scale(const BlockInfo& bi, const mxp_quant_cfg& cfg, double amax, uint32_t& flags) {
  const Info& s = bi.s;
  if (amax == 0) return min_positive_code(s);
  const Value a = value_from_double(amax);
  bool overflow = false;
  uint64_t code;
  if (cfg.scale_rule == MXP_SCALE_OCP || cfg.scale_rule == MXP_SCALE_OCP_EXPADJ) {
    int x = top_exp(a) - (bi.e.max_lsb + bitlen(bi.e.max_sig) - 1);
    if (cfg.scale_rule == MXP_SCALE_OCP_EXPADJ && element_saturates(bi, cfg.elem, a, x)) ++x;
    code = pow2_scale(s, x, overflow);
  } else {
    const mxp_round_mode mode = cfg.scale_rule == MXP_SCALE_NO_CLIP ? MXP_RND_UP : MXP_RND_NEAREST_EVEN;
    uint32_t fl = 0;
    const SigBits q = divide(a.sig, a.exp, bi.e.max_sig, bi.e.max_lsb);
    code = round_finite(s, false, q, mxp_rounding_make(mode, MXP_OVF_SATURATE, 0), fl);
    overflow = (fl & MXP_FLAG_OVERFLOW) != 0;
    if (decode(s, code).cls != MXP_CLASS_FINITE) code = min_positive_code(s);
  }
  if (overflow) {
    flags |= MXP_FLAG_OVERFLOW;
    code = (cfg.scale_overflow == MXP_OVF_SPECIAL && s.has_nan) ? s.nan_code : s.max_code;
  }
  return code;
}

uint64_t quantize_element(const BlockInfo& bi, const Value& scale, double x, const mxp_rounding& r, uint32_t& flags) {
  const Value v = value_from_double(x);
  if (v.cls != MXP_CLASS_FINITE) return round_special(bi.e, v.cls, v.sign, r, flags);
  return round_finite(bi.e, v.sign, divide(v.sig, v.exp, scale.sig, scale.exp), r, flags);
}

template <class T>
mxp_status quantize(const mxp_block_format* bf, const mxp_quant_cfg* cfg, const T* x, size_t n, uint8_t* elems,
                    size_t elems_size, uint8_t* scales, size_t scales_size, uint32_t* flags) {
  BlockInfo bi;
  mxp_status st = make_block_info(bf, bi);
  if (st != MXP_OK) return st;
  if (!cfg) return MXP_ERR_NULL;
  st = check_quant_cfg(bi, *cfg);
  if (st != MXP_OK) return st;
  if (n && (!x || !elems || !scales)) return MXP_ERR_NULL;
  const unsigned ew = static_cast<unsigned>(bi.e.width);
  const unsigned sw = static_cast<unsigned>(bi.s.width);
  const size_t blocks = (n + bi.k - 1) / bi.k;
  if (elems_size < packed_bytes(ew, n) || scales_size < packed_bytes(sw, blocks)) {
    return MXP_ERR_BUFFER;
  }
  std::memset(elems, 0, packed_bytes(ew, n));
  std::memset(scales, 0, packed_bytes(sw, blocks));
  uint32_t fl = 0;
  for (size_t j = 0; j < blocks; ++j) {
    const size_t lo = j * bi.k;
    const size_t hi = std::min(n, lo + bi.k);
    bool nan = false, inf = false;
    double amax = 0;
    for (size_t i = lo; i < hi; ++i) {
      const Value v = value_from_double(static_cast<double>(x[i]));
      if (v.cls == MXP_CLASS_NAN) nan = true;
      if (v.cls == MXP_CLASS_INF) inf = true;
      if (v.cls == MXP_CLASS_FINITE) amax = std::max(amax, std::abs(static_cast<double>(x[i])));
    }
    const bool nonfinite = nan || (inf && cfg->nonfinite == MXP_NONFINITE_NAN_SCALE);
    if (nonfinite && bi.s.has_nan) {
      put_bits(scales, j * sw, sw, bi.s.nan_code);
      continue;
    }
    if (nonfinite) fl |= MXP_FLAG_INVALID;
    const uint64_t code = select_scale(bi, *cfg, amax, fl);
    put_bits(scales, j * sw, sw, code);
    const Value scale = decode(bi.s, code);
    if (scale.cls != MXP_CLASS_FINITE) continue;
    for (size_t i = lo; i < hi; ++i) {
      const uint64_t c = quantize_element(bi, scale, static_cast<double>(x[i]), cfg->elem, fl);
      put_bits(elems, i * ew, ew, c);
    }
  }
  if (flags) *flags |= fl;
  return MXP_OK;
}

template <class T>
mxp_status dequantize(const mxp_block_format* bf, const uint8_t* elems, const uint8_t* scales, size_t n, T* out,
                      const mxp_format& out_fmt, uint32_t* flags) {
  BlockInfo bi;
  mxp_status st = make_block_info(bf, bi);
  if (st != MXP_OK) return st;
  if (n && (!elems || !scales || !out)) return MXP_ERR_NULL;
  Info o;
  make_info(&out_fmt, &o);
  const unsigned ew = static_cast<unsigned>(bi.e.width);
  const unsigned sw = static_cast<unsigned>(bi.s.width);
  const mxp_rounding r = mxp_rounding_ieee();
  uint32_t fl = 0;
  Value scale = make_nan();
  for (size_t i = 0; i < n; ++i) {
    if (i % bi.k == 0) scale = decode(bi.s, get_bits(scales, (i / bi.k) * sw, sw));
    const Value v = multiply(scale, decode(bi.e, get_bits(elems, i * ew, ew)), fl);
    const uint64_t bits = round_value(o, v, r, fl);
    if (sizeof(T) == 4) {
      const uint32_t b32 = static_cast<uint32_t>(bits);
      std::memcpy(&out[i], &b32, sizeof b32);
    } else {
      std::memcpy(&out[i], &bits, sizeof bits);
    }
  }
  if (flags) *flags |= fl;
  return MXP_OK;
}

}  // namespace
}  // namespace mxp

using mxp::BlockInfo;

extern "C" {

mxp_status mxp_block_format_check(const mxp_block_format* bf) {
  BlockInfo bi;
  return mxp::make_block_info(bf, bi);
}

static mxp_block_format make_bfmt(mxp_format elem) {
  mxp_block_format bf;
  bf.elem = elem;
  bf.scale = mxp_fmt_ocp_e8m0();
  bf.block_size = 32;
  return bf;
}

mxp_block_format mxp_bfmt_ocp_mxfp8_e5m2(void) { return make_bfmt(mxp_fmt_ocp_e5m2()); }
mxp_block_format mxp_bfmt_ocp_mxfp8_e4m3(void) { return make_bfmt(mxp_fmt_ocp_e4m3()); }
mxp_block_format mxp_bfmt_ocp_mxfp6_e3m2(void) { return make_bfmt(mxp_fmt_ocp_e3m2()); }
mxp_block_format mxp_bfmt_ocp_mxfp6_e2m3(void) { return make_bfmt(mxp_fmt_ocp_e2m3()); }
mxp_block_format mxp_bfmt_ocp_mxfp4_e2m1(void) { return make_bfmt(mxp_fmt_ocp_e2m1()); }
mxp_block_format mxp_bfmt_ocp_mxint8(void) { return make_bfmt(mxp_fmt_ocp_int8()); }

size_t mxp_block_count(const mxp_block_format* bf, size_t n) {
  if (!bf || bf->block_size == 0) return 0;
  return n / bf->block_size + (n % bf->block_size != 0);
}

size_t mxp_packed_bytes(unsigned width, size_t count) { return mxp::packed_bytes(width, count); }

size_t mxp_elem_bytes(const mxp_block_format* bf, size_t n) {
  return bf ? mxp::packed_bytes(mxp_format_width(&bf->elem), n) : 0;
}

size_t mxp_scale_bytes(const mxp_block_format* bf, size_t n) {
  return bf ? mxp::packed_bytes(mxp_format_width(&bf->scale), mxp_block_count(bf, n)) : 0;
}

mxp_status mxp_pack(unsigned width, const uint32_t* codes, size_t count, uint8_t* out, size_t out_size) {
  if (width < 1 || width > 32) return MXP_ERR_INVALID;
  if (count && (!codes || !out)) return MXP_ERR_NULL;
  if (out_size < mxp::packed_bytes(width, count)) return MXP_ERR_BUFFER;
  for (size_t i = 0; i < count; ++i) {
    if (codes[i] & ~mxp::low_mask(static_cast<int>(width))) return MXP_ERR_INVALID;
  }
  std::memset(out, 0, mxp::packed_bytes(width, count));
  for (size_t i = 0; i < count; ++i) mxp::put_bits(out, i * width, width, codes[i]);
  return MXP_OK;
}

mxp_status mxp_unpack(unsigned width, const uint8_t* in, size_t count, uint32_t* codes) {
  if (width < 1 || width > 32) return MXP_ERR_INVALID;
  if (count && (!in || !codes)) return MXP_ERR_NULL;
  for (size_t i = 0; i < count; ++i) {
    codes[i] = static_cast<uint32_t>(mxp::get_bits(in, i * width, width));
  }
  return MXP_OK;
}

mxp_quant_cfg mxp_quant_cfg_ocp(void) {
  mxp_quant_cfg cfg;
  cfg.scale_rule = MXP_SCALE_OCP;
  cfg.scale_overflow = MXP_OVF_SATURATE;
  cfg.nonfinite = MXP_NONFINITE_NAN_SCALE;
  cfg.elem = mxp_rounding_saturate();
  return cfg;
}

mxp_status mxp_select_scale(const mxp_block_format* bf, const mxp_quant_cfg* cfg, double amax, uint64_t* scale_code,
                            uint32_t* flags) {
  BlockInfo bi;
  mxp_status st = mxp::make_block_info(bf, bi);
  if (st != MXP_OK) return st;
  if (!cfg || !scale_code) return MXP_ERR_NULL;
  st = mxp::check_quant_cfg(bi, *cfg);
  if (st != MXP_OK) return st;
  if (mxp::value_from_double(amax).cls > MXP_CLASS_FINITE || amax < 0) return MXP_ERR_INVALID;
  uint32_t fl = 0;
  *scale_code = mxp::select_scale(bi, *cfg, amax, fl);
  if (flags) *flags |= fl;
  return MXP_OK;
}

mxp_status mxp_quantize_f32(const mxp_block_format* bf, const mxp_quant_cfg* cfg, const float* x, size_t n,
                            uint8_t* elems, size_t elems_size, uint8_t* scales, size_t scales_size, uint32_t* flags) {
  return mxp::quantize(bf, cfg, x, n, elems, elems_size, scales, scales_size, flags);
}

mxp_status mxp_quantize_f64(const mxp_block_format* bf, const mxp_quant_cfg* cfg, const double* x, size_t n,
                            uint8_t* elems, size_t elems_size, uint8_t* scales, size_t scales_size, uint32_t* flags) {
  return mxp::quantize(bf, cfg, x, n, elems, elems_size, scales, scales_size, flags);
}

mxp_status mxp_dequantize_f32(const mxp_block_format* bf, const uint8_t* elems, const uint8_t* scales, size_t n,
                              float* out, uint32_t* flags) {
  return mxp::dequantize(bf, elems, scales, n, out, mxp_fmt_binary32(), flags);
}

mxp_status mxp_dequantize_f64(const mxp_block_format* bf, const uint8_t* elems, const uint8_t* scales, size_t n,
                              double* out, uint32_t* flags) {
  return mxp::dequantize(bf, elems, scales, n, out, mxp_fmt_binary64(), flags);
}

}  // extern "C"
