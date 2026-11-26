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

#ifndef MXPLORE_SRC_CORE_HPP
#define MXPLORE_SRC_CORE_HPP

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "mxplore/format.h"

namespace mxp {

inline int bitlen(uint64_t x) {
#if defined(__GNUC__) || defined(__clang__)
  return x ? 64 - __builtin_clzll(x) : 0;
#else
  int n = 0;
  while (x) {
    ++n;
    x >>= 1;
  }
  return n;
#endif
}

inline uint64_t low_mask(int bits) {
  if (bits <= 0) return 0;
  return bits >= 64 ? ~0ull : (1ull << bits) - 1;
}

struct Info {
  mxp_format f;
  bool is_float;
  bool twos;
  int width;
  int p;
  int emin;
  int lsb_min;
  int bound;
  int sig_bits;
  uint64_t max_sig;
  int max_lsb;
  uint64_t neg_max_sig;
  uint64_t max_code;
  uint64_t sign_bit;
  uint64_t mag_mask;
  uint64_t code_mask;
  bool has_zero;
  bool has_neg_zero;
  bool has_inf;
  bool has_nan;
  uint64_t nan_code;
  uint64_t inf_code;
};

mxp_status make_info(const mxp_format* f, Info* out);
mxp_status check_rounding(const Info& in, const mxp_rounding& r);

struct Value {
  mxp_class cls;
  bool sign;
  int32_t exp;
  uint64_t sig;
};

inline Value make_nan() { return Value{MXP_CLASS_NAN, false, 0, 0}; }
inline Value make_inf(bool s) { return Value{MXP_CLASS_INF, s, 0, 0}; }
inline Value make_zero(bool s) { return Value{MXP_CLASS_ZERO, s, 0, 0}; }

inline Value decode(const Info& in, uint64_t code) {
  const mxp_format& f = in.f;
  if (!in.is_float) {
    if (in.twos) {
      if (code & in.sign_bit) return Value{MXP_CLASS_FINITE, true, f.int_lsb_exp, (0 - code) & in.code_mask};
      return code ? Value{MXP_CLASS_FINITE, false, f.int_lsb_exp, code} : make_zero(false);
    }
    const bool s = (code & in.sign_bit) != 0;
    const uint64_t mag = code & in.mag_mask;
    return mag ? Value{MXP_CLASS_FINITE, s, f.int_lsb_exp, mag} : make_zero(s);
  }
  const bool s = (code & in.sign_bit) != 0;
  const uint64_t mag = code & in.mag_mask;
  const int m = f.man_bits;
  const uint64_t ef = mag >> m;
  const uint64_t mant = mag & low_mask(m);
  switch (f.specials) {
    case MXP_SPECIALS_IEEE:
      if (ef == low_mask(f.exp_bits)) return mant ? make_nan() : make_inf(s);
      break;
    case MXP_SPECIALS_FN:
      if (mag == in.mag_mask) return make_nan();
      break;
    case MXP_SPECIALS_FNUZ:
      if (s && mag == 0) return make_nan();
      break;
    default:
      break;
  }
  if (f.subnormals && ef == 0) {
    return mant ? Value{MXP_CLASS_FINITE, s, in.lsb_min, mant} : make_zero(s);
  }
  return Value{MXP_CLASS_FINITE, s, static_cast<int32_t>(ef) - f.bias - m, (1ull << m) | mant};
}

inline Value value_from_double(double x) {
  uint64_t bits;
  std::memcpy(&bits, &x, sizeof bits);
  const bool s = (bits >> 63) != 0;
  const uint64_t ef = (bits >> 52) & 0x7ff;
  const uint64_t mant = bits & low_mask(52);
  if (ef == 0x7ff) return mant ? make_nan() : make_inf(s);
  if (ef == 0) return mant ? Value{MXP_CLASS_FINITE, s, -1074, mant} : make_zero(s);
  return Value{MXP_CLASS_FINITE, s, static_cast<int32_t>(ef) - 1075, mant | (1ull << 52)};
}

// Magnitude sig*2^exp plus a sticky remainder below 2^exp; with sticky, sig must reach below the guard bit.
struct SigBits {
  uint64_t sig;
  int exp;
  bool sticky;

  int top() const { return exp + bitlen(sig) - 1; }
  uint64_t window(int lsb) const {
    const int d = exp - lsb;
    if (d >= 64 || d <= -64) return 0;
    return d >= 0 ? sig << d : sig >> -d;
  }
  bool at_or_above(int e) const { return top() >= e; }
  bool bit(int e) const {
    const int d = e - exp;
    return d >= 0 && d < 64 && ((sig >> d) & 1);
  }
  bool below(int e) const {
    const int d = e - exp;
    if (d <= 0) return sticky;
    return (sig & low_mask(d)) != 0 || sticky;
  }
};

inline uint64_t extreme_code(const Info& in, bool sign) {
  if (sign && !in.f.has_sign) return 0;
  if (!in.is_float && in.twos) return sign ? (0 - in.neg_max_sig) & in.code_mask : in.max_sig;
  return (sign ? in.sign_bit : 0) | in.max_code;
}

inline uint64_t zero_code(const Info& in, bool sign, const mxp_rounding& r) {
  return (sign && in.has_neg_zero && r.zero_sign == MXP_ZERO_IEEE) ? in.sign_bit : 0;
}

inline uint64_t finite_code(const Info& in, bool sign, uint64_t kept, int lsb) {
  if (!in.is_float) {
    if (in.twos) return sign ? (0 - kept) & in.code_mask : kept;
    return (sign ? in.sign_bit : 0) | kept;
  }
  const int m = in.f.man_bits;
  uint64_t mag = kept;
  if (kept >> (in.p - 1)) {
    const uint64_t ef = static_cast<uint64_t>(lsb + in.p - 1 + in.f.bias);
    mag = (ef << m) | (kept & low_mask(m));
  }
  return (sign ? in.sign_bit : 0) | mag;
}

inline bool exceeds_max(const Info& in, uint64_t kept, int lsb) {
  const int t1 = lsb + bitlen(kept);
  const int t2 = in.max_lsb + bitlen(in.max_sig);
  if (t1 != t2) return t1 > t2;
  if (lsb >= in.max_lsb) return (kept << (lsb - in.max_lsb)) > in.max_sig;
  return kept > (in.max_sig << (in.max_lsb - lsb));
}

inline uint64_t overflow_code(const Info& in, bool sign, uint64_t kept, const mxp_rounding& r, uint32_t& flags) {
  flags |= MXP_FLAG_OVERFLOW;
  if (r.overflow == MXP_OVF_WRAP) return (sign ? 0 - kept : kept) & in.code_mask;
  flags |= MXP_FLAG_INEXACT;
  const bool toward = r.overflow == MXP_OVF_SATURATE || r.mode == MXP_RND_TOWARD_ZERO || r.mode == MXP_RND_ODD ||
                      (r.mode == MXP_RND_UP && sign) || (r.mode == MXP_RND_DOWN && !sign);
  if (!toward) {
    if (in.has_inf && (!sign || in.f.has_sign)) return in.inf_code | (sign ? in.sign_bit : 0);
    if (in.has_nan) return in.nan_code;
  }
  return extreme_code(in, sign);
}

template <class Bits>
uint64_t round_finite(const Info& in, bool sign, const Bits& b, const mxp_rounding& r, uint32_t& flags) {
  const int top = b.top();
  const bool tiny = in.is_float && top < in.emin;
  uint64_t kept = 0;
  int lsb = in.lsb_min;
  bool huge = false;
  bool inexact = true;
  if (tiny && !in.f.subnormals) {
    kept = 1ull << (in.p - 1);
    lsb = in.emin - (in.p - 1);
  } else if (tiny && r.flush_subnormals) {
    kept = 0;
  } else {
    if (in.is_float) lsb = std::max(top, in.emin) - (in.p - 1);
    kept = b.window(lsb);
    huge = b.at_or_above(lsb + 64);
    const bool guard = b.bit(lsb - 1);
    const bool rest = b.below(lsb - 1);
    inexact = guard || rest;
    bool inc = false;
    switch (r.mode) {
      case MXP_RND_NEAREST_EVEN:
        inc = guard && (rest || (kept & 1));
        break;
      case MXP_RND_NEAREST_AWAY:
        inc = guard;
        break;
      case MXP_RND_UP:
        inc = inexact && !sign;
        break;
      case MXP_RND_DOWN:
        inc = inexact && sign;
        break;
      case MXP_RND_ODD:
        kept |= inexact ? 1 : 0;
        break;
      default:
        break;
    }
    if (inc && ++kept == 0) huge = true;
    if (in.is_float && kept == (1ull << in.p)) {
      kept >>= 1;
      ++lsb;
    }
  }
  if (inexact) flags |= MXP_FLAG_INEXACT;
  if (tiny && inexact) flags |= MXP_FLAG_UNDERFLOW;
  if (kept == 0 && !huge) return zero_code(in, sign, r);
  bool ovf = huge || (sign && !in.f.has_sign);
  if (!ovf) ovf = in.is_float ? exceeds_max(in, kept, lsb) : kept > (sign ? in.neg_max_sig : in.max_sig);
  if (ovf) return overflow_code(in, sign, kept, r, flags);
  return finite_code(in, sign, kept, lsb);
}

inline uint64_t round_special(const Info& in, mxp_class cls, bool sign, const mxp_rounding& r, uint32_t& flags) {
  if (cls == MXP_CLASS_NAN) {
    if (in.has_nan) return in.nan_code;
    flags |= MXP_FLAG_INVALID;
    return 0;
  }
  if (cls == MXP_CLASS_INF) {
    if (!in.is_float) {
      flags |= MXP_FLAG_INVALID;
      return extreme_code(in, sign);
    }
    if (r.overflow != MXP_OVF_SATURATE && in.has_inf && (!sign || in.f.has_sign)) {
      return in.inf_code | (sign ? in.sign_bit : 0);
    }
    flags |= MXP_FLAG_OVERFLOW;
    if (r.overflow == MXP_OVF_SPECIAL && in.has_nan) return in.nan_code;
    return extreme_code(in, sign);
  }
  if (in.has_zero) return zero_code(in, sign, r);
  flags |= MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW;
  return (sign && in.f.has_sign) ? in.sign_bit : 0;
}

inline Value multiply(const Value& a, const Value& b, uint32_t& flags) {
  if (a.cls == MXP_CLASS_NAN || b.cls == MXP_CLASS_NAN) return make_nan();
  const bool s = a.sign != b.sign;
  const bool zero = a.cls == MXP_CLASS_ZERO || b.cls == MXP_CLASS_ZERO;
  if (a.cls == MXP_CLASS_INF || b.cls == MXP_CLASS_INF) {
    if (!zero) return make_inf(s);
    flags |= MXP_FLAG_INVALID;
    return make_nan();
  }
  if (zero) return make_zero(s);
  return Value{MXP_CLASS_FINITE, s, a.exp + b.exp, a.sig * b.sig};
}

inline uint64_t round_value(const Info& in, const Value& v, const mxp_rounding& r, uint32_t& flags) {
  if (v.cls != MXP_CLASS_FINITE) return round_special(in, v.cls, v.sign, r, flags);
  return round_finite(in, v.sign, SigBits{v.sig, v.exp, false}, r, flags);
}

}  // namespace mxp

#endif
