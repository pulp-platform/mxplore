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

#include "core.hpp"

namespace mxp {

namespace {

mxp_status make_float_info(const mxp_format& f, Info& in) {
  if (f.int_encoding || f.int_symmetric || f.int_lsb_exp) return MXP_ERR_INVALID;
  if (f.has_sign > 1 || f.subnormals > 1 || f.specials > MXP_SPECIALS_FNUZ) return MXP_ERR_INVALID;
  if (f.exp_bits < 1 || f.exp_bits > 11 || f.man_bits > 52) return MXP_ERR_UNSUPPORTED;
  if (f.bias < -4096 || f.bias > 4096) return MXP_ERR_UNSUPPORTED;
  if (f.specials == MXP_SPECIALS_IEEE && f.man_bits == 0) return MXP_ERR_INVALID;
  if (f.specials == MXP_SPECIALS_FNUZ && (!f.has_sign || !f.subnormals)) return MXP_ERR_INVALID;
  const int e = f.exp_bits;
  const int m = f.man_bits;
  in.is_float = true;
  in.width = f.has_sign + e + m;
  if (in.width > 64) return MXP_ERR_UNSUPPORTED;
  in.p = m + 1;
  in.sig_bits = in.p;
  in.emin = (f.subnormals ? 1 : 0) - f.bias;
  in.lsb_min = in.emin - m;
  in.mag_mask = low_mask(e + m);
  in.sign_bit = f.has_sign ? 1ull << (e + m) : 0;
  in.code_mask = low_mask(in.width);
  in.has_zero = f.subnormals != 0;
  in.has_neg_zero = in.has_zero && f.has_sign && f.specials != MXP_SPECIALS_FNUZ;
  in.has_inf = f.specials == MXP_SPECIALS_IEEE;
  in.has_nan = f.specials != MXP_SPECIALS_NONE;
  const uint64_t efmax = low_mask(e);
  switch (f.specials) {
    case MXP_SPECIALS_IEEE:
      in.max_code = ((efmax - 1) << m) | low_mask(m);
      in.nan_code = (efmax << m) | (1ull << (m - 1));
      in.inf_code = efmax << m;
      break;
    case MXP_SPECIALS_FN:
      in.max_code = in.mag_mask - 1;
      in.nan_code = in.mag_mask;
      break;
    case MXP_SPECIALS_FNUZ:
      in.max_code = in.mag_mask;
      in.nan_code = in.sign_bit;
      break;
    default:
      in.max_code = in.mag_mask;
      break;
  }
  const Value mx = decode(in, in.max_code);
  if (mx.cls != MXP_CLASS_FINITE) return MXP_ERR_INVALID;
  in.max_sig = mx.sig;
  in.max_lsb = mx.exp;
  in.neg_max_sig = mx.sig;
  in.bound = mx.exp + bitlen(mx.sig);
  if (in.bound > 1024 || in.lsb_min < -1074) return MXP_ERR_UNSUPPORTED;
  return MXP_OK;
}

mxp_status make_int_info(const mxp_format& f, Info& in) {
  if (f.exp_bits || f.specials || f.subnormals || f.bias) return MXP_ERR_INVALID;
  if (f.has_sign > 1 || f.int_encoding > MXP_INT_SIGN_MAGNITUDE || f.int_symmetric > 1) {
    return MXP_ERR_INVALID;
  }
  in.is_float = false;
  in.width = f.has_sign + f.man_bits;
  if (f.man_bits < 1 || in.width > 32) return MXP_ERR_UNSUPPORTED;
  if (f.int_lsb_exp < -1074 || f.int_lsb_exp > 990) return MXP_ERR_UNSUPPORTED;
  in.twos = f.has_sign && f.int_encoding == MXP_INT_TWOS_COMPLEMENT;
  in.p = f.man_bits;
  in.lsb_min = f.int_lsb_exp;
  in.emin = f.int_lsb_exp + f.man_bits - 1;
  in.max_sig = low_mask(f.man_bits);
  in.max_lsb = f.int_lsb_exp;
  in.max_code = in.max_sig;
  if (!f.has_sign) {
    in.neg_max_sig = 0;
  } else {
    in.neg_max_sig = (in.twos && !f.int_symmetric) ? 1ull << f.man_bits : in.max_sig;
  }
  in.sig_bits = bitlen(std::max(in.max_sig, in.neg_max_sig));
  in.bound = f.int_lsb_exp + in.sig_bits;
  in.code_mask = low_mask(in.width);
  in.sign_bit = f.has_sign ? 1ull << (in.width - 1) : 0;
  in.mag_mask = low_mask(f.man_bits);
  in.has_zero = true;
  in.has_neg_zero = f.has_sign && !in.twos;
  return MXP_OK;
}

}  // namespace

mxp_status make_info(const mxp_format* f, Info* out) {
  if (!f || !out) return MXP_ERR_NULL;
  Info in{};
  in.f = *f;
  mxp_status st = MXP_ERR_INVALID;
  if (f->kind == MXP_KIND_FLOAT) st = make_float_info(*f, in);
  if (f->kind == MXP_KIND_INT) st = make_int_info(*f, in);
  if (st == MXP_OK) *out = in;
  return st;
}

mxp_status check_rounding(const Info& in, const mxp_rounding& r) {
  if (r.mode > MXP_RND_ODD || r.overflow > MXP_OVF_WRAP || r.flush_subnormals > 1 || r.zero_sign > MXP_ZERO_POSITIVE) {
    return MXP_ERR_INVALID;
  }
  if (r.overflow == MXP_OVF_WRAP && (in.is_float || (in.f.has_sign && !in.twos))) {
    return MXP_ERR_UNSUPPORTED;
  }
  return MXP_OK;
}

}  // namespace mxp

using mxp::Info;
using mxp::Value;

extern "C" {

mxp_rounding mxp_rounding_make(mxp_round_mode mode, mxp_overflow_mode overflow, int flush_subnormals) {
  mxp_rounding r;
  r.mode = static_cast<uint8_t>(mode);
  r.overflow = static_cast<uint8_t>(overflow);
  r.flush_subnormals = flush_subnormals ? 1 : 0;
  r.zero_sign = MXP_ZERO_IEEE;
  return r;
}

mxp_rounding mxp_rounding_ieee(void) { return mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SPECIAL, 0); }

mxp_rounding mxp_rounding_saturate(void) { return mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SATURATE, 0); }

const char* mxp_status_string(mxp_status status) {
  switch (status) {
    case MXP_OK:
      return "ok";
    case MXP_ERR_NULL:
      return "null pointer";
    case MXP_ERR_INVALID:
      return "invalid argument";
    case MXP_ERR_UNSUPPORTED:
      return "unsupported configuration";
    case MXP_ERR_BUFFER:
      return "buffer too small";
  }
  return "unknown status";
}

#define MXP_STR_(x) #x
#define MXP_STR(x) MXP_STR_(x)

const char* mxp_version_string(void) {
  return MXP_STR(MXPLORE_VERSION_MAJOR) "." MXP_STR(MXPLORE_VERSION_MINOR) "." MXP_STR(MXPLORE_VERSION_PATCH);
}

mxp_format mxp_format_float(unsigned exp_bits, unsigned man_bits, int bias, mxp_specials specials, int subnormals,
                            int has_sign) {
  mxp_format f{};
  f.kind = MXP_KIND_FLOAT;
  f.has_sign = has_sign ? 1 : 0;
  f.exp_bits = static_cast<uint8_t>(exp_bits);
  f.man_bits = static_cast<uint8_t>(man_bits);
  f.specials = static_cast<uint8_t>(specials);
  f.subnormals = subnormals ? 1 : 0;
  f.bias = bias;
  return f;
}

mxp_format mxp_format_int(unsigned width, int lsb_exp, int has_sign, mxp_int_encoding encoding, int symmetric) {
  mxp_format f{};
  f.kind = MXP_KIND_INT;
  f.has_sign = has_sign ? 1 : 0;
  f.man_bits = static_cast<uint8_t>(width > f.has_sign ? width - f.has_sign : 0);
  f.int_encoding = static_cast<uint8_t>(encoding);
  f.int_symmetric = symmetric ? 1 : 0;
  f.int_lsb_exp = lsb_exp;
  return f;
}

mxp_status mxp_format_check(const mxp_format* f) {
  Info in;
  return mxp::make_info(f, &in);
}

unsigned mxp_format_width(const mxp_format* f) {
  Info in;
  return mxp::make_info(f, &in) == MXP_OK ? static_cast<unsigned>(in.width) : 0;
}

mxp_status mxp_format_get_props(const mxp_format* f, mxp_format_props* out) {
  Info in;
  mxp_status st = mxp::make_info(f, &in);
  if (st != MXP_OK) return st;
  if (!out) return MXP_ERR_NULL;
  mxp_format_props p{};
  p.width = static_cast<uint32_t>(in.width);
  p.precision = static_cast<uint32_t>(in.p);
  p.emin = in.emin;
  p.emax = in.max_lsb + mxp::bitlen(in.max_sig) - 1;
  p.has_zero = in.has_zero;
  p.has_neg_zero = in.has_neg_zero;
  p.has_inf = in.has_inf;
  p.has_nan = in.has_nan;
  p.max_code = in.max_code;
  p.min_code = (in.is_float && !in.f.subnormals) ? 0 : 1;
  p.nan_code = in.nan_code;
  const Value mn = mxp::decode(in, p.min_code);
  p.max_value = std::ldexp(static_cast<double>(in.max_sig), in.max_lsb);
  p.min_value = std::ldexp(static_cast<double>(mn.sig), mn.exp);
  *out = p;
  return MXP_OK;
}

mxp_format mxp_fmt_binary64(void) { return mxp_format_float(11, 52, 1023, MXP_SPECIALS_IEEE, 1, 1); }
mxp_format mxp_fmt_binary32(void) { return mxp_format_float(8, 23, 127, MXP_SPECIALS_IEEE, 1, 1); }
mxp_format mxp_fmt_binary16(void) { return mxp_format_float(5, 10, 15, MXP_SPECIALS_IEEE, 1, 1); }
mxp_format mxp_fmt_bfloat16(void) { return mxp_format_float(8, 7, 127, MXP_SPECIALS_IEEE, 1, 1); }
mxp_format mxp_fmt_ocp_e5m2(void) { return mxp_format_float(5, 2, 15, MXP_SPECIALS_IEEE, 1, 1); }
mxp_format mxp_fmt_ocp_e4m3(void) { return mxp_format_float(4, 3, 7, MXP_SPECIALS_FN, 1, 1); }
mxp_format mxp_fmt_ocp_e3m2(void) { return mxp_format_float(3, 2, 3, MXP_SPECIALS_NONE, 1, 1); }
mxp_format mxp_fmt_ocp_e2m3(void) { return mxp_format_float(2, 3, 1, MXP_SPECIALS_NONE, 1, 1); }
mxp_format mxp_fmt_ocp_e2m1(void) { return mxp_format_float(2, 1, 1, MXP_SPECIALS_NONE, 1, 1); }
mxp_format mxp_fmt_ocp_e8m0(void) { return mxp_format_float(8, 0, 127, MXP_SPECIALS_FN, 0, 0); }
mxp_format mxp_fmt_ocp_int8(void) { return mxp_format_int(8, -6, 1, MXP_INT_TWOS_COMPLEMENT, 1); }
mxp_format mxp_fmt_e4m3fnuz(void) { return mxp_format_float(4, 3, 8, MXP_SPECIALS_FNUZ, 1, 1); }
mxp_format mxp_fmt_e5m2fnuz(void) { return mxp_format_float(5, 2, 16, MXP_SPECIALS_FNUZ, 1, 1); }

mxp_status mxp_decode(const mxp_format* f, uint64_t code, mxp_unpacked* out) {
  Info in;
  mxp_status st = mxp::make_info(f, &in);
  if (st != MXP_OK) return st;
  if (!out) return MXP_ERR_NULL;
  if (code & ~in.code_mask) return MXP_ERR_INVALID;
  const Value v = mxp::decode(in, code);
  out->cls = static_cast<uint8_t>(v.cls);
  out->sign = v.sign;
  out->exp = v.exp;
  out->sig = v.sig;
  return MXP_OK;
}

mxp_status mxp_encode(const mxp_format* f, mxp_unpacked value, mxp_rounding rounding, uint64_t* code, uint32_t* flags) {
  Info in;
  mxp_status st = mxp::make_info(f, &in);
  if (st != MXP_OK) return st;
  if (!code) return MXP_ERR_NULL;
  st = mxp::check_rounding(in, rounding);
  if (st != MXP_OK) return st;
  if (value.cls > MXP_CLASS_NAN || value.sign > 1) return MXP_ERR_INVALID;
  if ((value.cls == MXP_CLASS_FINITE) != (value.sig != 0)) return MXP_ERR_INVALID;
  if (value.exp < -(1 << 24) || value.exp > (1 << 24)) return MXP_ERR_UNSUPPORTED;
  uint32_t fl = 0;
  const Value v{static_cast<mxp_class>(value.cls), value.sign != 0, value.exp, value.sig};
  *code = mxp::round_value(in, v, rounding, fl);
  if (flags) *flags |= fl;
  return MXP_OK;
}

mxp_status mxp_to_double(const mxp_format* f, uint64_t code, double* out) {
  mxp_unpacked u;
  mxp_status st = mxp_decode(f, code, &u);
  if (st != MXP_OK) return st;
  if (!out) return MXP_ERR_NULL;
  switch (u.cls) {
    case MXP_CLASS_NAN:
      *out = std::nan("");
      break;
    case MXP_CLASS_INF:
      *out = u.sign ? -HUGE_VAL : HUGE_VAL;
      break;
    case MXP_CLASS_ZERO:
      *out = u.sign ? -0.0 : 0.0;
      break;
    default:
      *out = std::ldexp(u.sign ? -static_cast<double>(u.sig) : static_cast<double>(u.sig), u.exp);
  }
  return MXP_OK;
}

mxp_status mxp_from_double(const mxp_format* f, double x, mxp_rounding rounding, uint64_t* code, uint32_t* flags) {
  const Value v = mxp::value_from_double(x);
  mxp_unpacked u;
  u.cls = static_cast<uint8_t>(v.cls);
  u.sign = v.sign;
  u.exp = v.exp;
  u.sig = v.sig;
  return mxp_encode(f, u, rounding, code, flags);
}

mxp_status mxp_convert(const mxp_format* from, uint64_t code, const mxp_format* to, mxp_rounding rounding,
                       uint64_t* out, uint32_t* flags) {
  mxp_unpacked u;
  mxp_status st = mxp_decode(from, code, &u);
  if (st != MXP_OK) return st;
  return mxp_encode(to, u, rounding, out, flags);
}

}  // extern "C"
