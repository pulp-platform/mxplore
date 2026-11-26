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

// Brute-force oracle: spec-level decoding plus nearest-neighbour search over the value lattice.

#include <algorithm>
#include <cmath>
#include <vector>

#include "harness.hpp"
#include "mxplore/format.h"

namespace {

struct Decoded {
  int cls;
  double v;
};

Decoded spec_decode(const mxp_format& f, uint64_t code) {
  if (f.kind == MXP_KIND_INT) {
    const int w = f.has_sign + f.man_bits;
    const bool neg = f.has_sign && ((code >> (w - 1)) & 1);
    double k;
    if (!f.has_sign) {
      k = static_cast<double>(code);
    } else if (f.int_encoding == MXP_INT_TWOS_COMPLEMENT) {
      k = neg ? static_cast<double>(code) - std::ldexp(1.0, w) : static_cast<double>(code);
    } else {
      const double mag = static_cast<double>(code & ((1ull << (w - 1)) - 1));
      k = neg ? -mag : mag;
    }
    if (k == 0) return {0, neg ? -0.0 : 0.0};
    return {1, std::ldexp(k, f.int_lsb_exp)};
  }
  const int e = f.exp_bits, m = f.man_bits;
  const bool neg = f.has_sign && ((code >> (e + m)) & 1);
  const uint64_t ef = (code >> m) & ((1ull << e) - 1);
  const uint64_t mf = code & ((1ull << m) - 1);
  const bool all_e = ef == (1ull << e) - 1, all_m = mf == (1ull << m) - 1;
  if (f.specials == MXP_SPECIALS_IEEE && all_e) return mf ? Decoded{3, NAN} : Decoded{2, neg ? -INFINITY : INFINITY};
  if (f.specials == MXP_SPECIALS_FN && all_e && all_m) return {3, NAN};
  if (f.specials == MXP_SPECIALS_FNUZ && neg && ef == 0 && mf == 0) return {3, NAN};
  const double frac = static_cast<double>(mf) / std::ldexp(1.0, m);
  double mag;
  if (f.subnormals && ef == 0) {
    mag = std::ldexp(frac, 1 - f.bias);
  } else {
    mag = std::ldexp(1.0 + frac, static_cast<int>(ef) - f.bias);
  }
  if (mag == 0) return {0, neg ? -0.0 : 0.0};
  return {1, neg ? -mag : mag};
}

struct Point {
  double v;
  uint64_t code;
  bool in_range;
  bool odd;
};

struct FloatOracle {
  mxp_format f;
  int p, emin, width;
  uint64_t sign_bit, max_code, nan_code, inf_code;
  bool has_nan, has_inf, has_zero, has_neg_zero;
  double max_v, min_v, min_normal;
  std::vector<Point> lattice;

  bool odd_sig(double v) const {
    if (v == 0) return false;
    const double a = std::fabs(v);
    const int q = std::max(std::ilogb(a), emin) - (p - 1);
    return std::fmod(std::ldexp(a, -q), 2.0) != 0;
  }

  explicit FloatOracle(const mxp_format& fmt) : f(fmt) {
    p = f.man_bits + 1;
    emin = (f.subnormals ? 1 : 0) - f.bias;
    width = f.has_sign + f.exp_bits + f.man_bits;
    sign_bit = f.has_sign ? 1ull << (width - 1) : 0;
    has_nan = f.specials != MXP_SPECIALS_NONE;
    has_inf = f.specials == MXP_SPECIALS_IEEE;
    has_zero = f.subnormals;
    has_neg_zero = has_zero && f.has_sign && f.specials != MXP_SPECIALS_FNUZ;
    nan_code = 0;
    inf_code = has_inf ? ((1ull << f.exp_bits) - 1) << f.man_bits : 0;
    max_v = -1;
    min_v = INFINITY;
    for (uint64_t c = 0; c < (1ull << width); ++c) {
      const Decoded d = spec_decode(f, c);
      if (d.cls == 3 && !nan_code) nan_code = c;
      if (d.cls == 1 && d.v > max_v) max_v = d.v, max_code = c;
      if (d.cls == 1 && d.v > 0) min_v = std::min(min_v, d.v);
      if (d.cls == 1 || (d.cls == 0 && !std::signbit(d.v))) {
        lattice.push_back({d.v, c, true, odd_sig(d.v)});
        if (!f.has_sign && d.v != 0) lattice.push_back({-d.v, 0, false, odd_sig(d.v)});
      }
    }
    if (f.specials == MXP_SPECIALS_IEEE) nan_code = inf_code | (1ull << (f.man_bits - 1));
    min_normal = std::ldexp(1.0, emin);
    const double q = std::ldexp(1.0, std::max(std::ilogb(max_v), emin) - (p - 1));
    lattice.push_back({max_v + q, 0, false, odd_sig(max_v + q)});
    lattice.push_back({-(max_v + q), 0, false, odd_sig(max_v + q)});
    std::sort(lattice.begin(), lattice.end(), [](const Point& a, const Point& b) { return a.v < b.v; });
  }

  uint64_t extreme(bool neg) const {
    if (neg && !f.has_sign) return 0;
    return (neg ? sign_bit : 0) | max_code;
  }

  uint64_t overflow(bool neg, const mxp_rounding& r, uint32_t& fl) const {
    fl |= MXP_FLAG_OVERFLOW | MXP_FLAG_INEXACT;
    const bool toward = r.overflow == MXP_OVF_SATURATE || r.mode == MXP_RND_TOWARD_ZERO || r.mode == MXP_RND_ODD ||
                        (r.mode == MXP_RND_UP && neg) || (r.mode == MXP_RND_DOWN && !neg);
    if (!toward && has_inf && (!neg || f.has_sign)) return inf_code | (neg ? sign_bit : 0);
    if (!toward && has_nan) return nan_code;
    return extreme(neg);
  }

  uint64_t zero(bool neg, const mxp_rounding& r) const {
    return (neg && has_neg_zero && r.zero_sign == MXP_ZERO_IEEE) ? sign_bit : 0;
  }

  uint64_t round(double x, const mxp_rounding& r, uint32_t& fl) const {
    fl = 0;
    const bool neg = std::signbit(x);
    if (std::isnan(x)) {
      if (has_nan) return nan_code;
      fl = MXP_FLAG_INVALID;
      return 0;
    }
    if (std::isinf(x)) {
      if (r.overflow != MXP_OVF_SATURATE && has_inf && (!neg || f.has_sign)) {
        return inf_code | (neg ? sign_bit : 0);
      }
      fl = MXP_FLAG_OVERFLOW;
      return (r.overflow == MXP_OVF_SPECIAL && has_nan) ? nan_code : extreme(neg);
    }
    const double ax = std::fabs(x);
    if (x == 0) {
      if (has_zero) return zero(neg, r);
      fl = MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW;
      return neg && f.has_sign ? sign_bit : 0;
    }
    if (!f.subnormals && ax < min_v) {
      fl = MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW;
      if (neg && !f.has_sign) return overflow(true, r, fl);
      return neg ? sign_bit : 0;
    }
    if (f.subnormals && r.flush_subnormals && ax < min_normal) {
      fl = MXP_FLAG_INEXACT | MXP_FLAG_UNDERFLOW;
      return zero(neg, r);
    }
    if (x > lattice.back().v) return overflow(false, r, fl);
    if (x < lattice.front().v) return overflow(true, r, fl);
    const auto it =
        std::lower_bound(lattice.begin(), lattice.end(), x, [](const Point& a, double v) { return a.v < v; });
    const Point* chosen = &*it;
    if (it->v != x) {
      const Point& hi = *it;
      const Point& lo = *(it - 1);
      const Point* small = std::fabs(lo.v) < std::fabs(hi.v) ? &lo : &hi;
      const Point* large = small == &lo ? &hi : &lo;
      const double dlo = x - lo.v, dhi = hi.v - x;
      const Point* nearest = dlo < dhi ? &lo : &hi;
      switch (r.mode) {
        case MXP_RND_NEAREST_EVEN:
          if (dlo != dhi)
            chosen = nearest;
          else if (lo.odd != hi.odd)
            chosen = lo.odd ? &hi : &lo;
          else
            chosen = large;
          break;
        case MXP_RND_NEAREST_AWAY:
          chosen = dlo != dhi ? nearest : large;
          break;
        case MXP_RND_TOWARD_ZERO:
          chosen = small;
          break;
        case MXP_RND_UP:
          chosen = &hi;
          break;
        case MXP_RND_DOWN:
          chosen = &lo;
          break;
        default:
          chosen = lo.odd != hi.odd ? (lo.odd ? &lo : &hi) : small;
          break;
      }
      fl |= MXP_FLAG_INEXACT;
      if (f.subnormals && ax < min_normal) fl |= MXP_FLAG_UNDERFLOW;
    }
    if (!chosen->in_range) return overflow(neg, r, fl);
    if (chosen->v == 0) return zero(neg, r);
    return chosen->code;
  }
};

struct IntOracle {
  mxp_format f;
  int w;
  double kmax, kmin;

  explicit IntOracle(const mxp_format& fmt) : f(fmt) {
    w = f.has_sign + f.man_bits;
    kmax = std::ldexp(1.0, f.man_bits) - 1;
    if (!f.has_sign)
      kmin = 0;
    else if (f.int_encoding == MXP_INT_TWOS_COMPLEMENT && !f.int_symmetric)
      kmin = -std::ldexp(1.0, w - 1);
    else
      kmin = -kmax;
  }

  uint64_t encode(double k, bool neg) const {
    const double mod = std::ldexp(1.0, w);
    if (k == 0) return (neg && f.has_sign && f.int_encoding == MXP_INT_SIGN_MAGNITUDE) ? 1ull << (w - 1) : 0;
    if (f.has_sign && f.int_encoding == MXP_INT_SIGN_MAGNITUDE) {
      return k < 0 ? (1ull << (w - 1)) | static_cast<uint64_t>(-k) : static_cast<uint64_t>(k);
    }
    return static_cast<uint64_t>(k < 0 ? k + mod : k);
  }

  uint64_t round(double x, const mxp_rounding& r, uint32_t& fl) const {
    fl = 0;
    const bool neg = std::signbit(x);
    if (std::isnan(x)) {
      fl = MXP_FLAG_INVALID;
      return 0;
    }
    if (std::isinf(x)) {
      fl = MXP_FLAG_INVALID;
      return encode(neg ? kmin : kmax, neg);
    }
    const double t = std::ldexp(x, -f.int_lsb_exp);
    const double lo = std::floor(t), hi = std::ceil(t);
    double k = lo;
    if (lo != hi) {
      fl |= MXP_FLAG_INEXACT;
      const double frac = t - lo;
      const double small = t > 0 ? lo : hi, large = t > 0 ? hi : lo;
      const bool lo_odd = std::fmod(lo, 2.0) != 0;
      switch (r.mode) {
        case MXP_RND_NEAREST_EVEN:
          k = frac < 0.5 ? lo : frac > 0.5 ? hi : (lo_odd ? hi : lo);
          break;
        case MXP_RND_NEAREST_AWAY:
          k = frac < 0.5 ? lo : frac > 0.5 ? hi : large;
          break;
        case MXP_RND_TOWARD_ZERO:
          k = small;
          break;
        case MXP_RND_UP:
          k = hi;
          break;
        case MXP_RND_DOWN:
          k = lo;
          break;
        default:
          k = lo_odd ? lo : hi;
          break;
      }
    }
    if (k > kmax || k < kmin) {
      fl |= MXP_FLAG_OVERFLOW;
      if (r.overflow == MXP_OVF_WRAP) {
        double m = std::fmod(k, std::ldexp(1.0, w));
        if (m < 0) m += std::ldexp(1.0, w);
        return static_cast<uint64_t>(m);
      }
      fl |= MXP_FLAG_INEXACT;
      return encode(k > kmax ? kmax : kmin, k < 0);
    }
    return encode(k, neg && r.zero_sign == MXP_ZERO_IEEE);
  }
};

std::vector<double> float_inputs(const FloatOracle& o) {
  std::vector<double> xs = {0.0,         INFINITY,    NAN,         1e300,          1e-300,        5e-324,
                            o.max_v * 2, o.min_v / 2, o.min_v / 4, o.min_v * 0.75, o.min_v * 1.5, o.min_normal * 0.999};
  const auto& l = o.lattice;
  for (size_t i = 0; i < l.size(); ++i) {
    xs.push_back(l[i].v);
    if (i + 1 < l.size()) {
      const double a = l[i].v, d = l[i + 1].v - l[i].v;
      xs.push_back(a + d / 2);
      xs.push_back(a + d / 4);
      xs.push_back(a + 3 * d / 4);
    }
  }
  xs.push_back(l.back().v * 1.25);
  const size_t n = xs.size();
  for (size_t i = 0; i < n; ++i) xs.push_back(-xs[i]);
  return xs;
}

std::vector<double> int_inputs(const IntOracle& o) {
  std::vector<double> xs = {0.0, INFINITY, NAN, 1e300, std::ldexp(1.0, o.f.int_lsb_exp - 9)};
  for (double k = o.kmin - 3; k <= o.kmax + 3; k += 0.25) xs.push_back(std::ldexp(k, o.f.int_lsb_exp));
  xs.push_back(std::ldexp(o.kmax * 4 + 0.5, o.f.int_lsb_exp));
  const size_t n = xs.size();
  for (size_t i = 0; i < n; ++i) xs.push_back(-xs[i]);
  return xs;
}

template <class Oracle>
void check_format(const mxp_format& f, const Oracle& oracle, const std::vector<double>& xs, bool allow_wrap) {
  const unsigned width = mxp_format_width(&f);
  for (uint64_t c = 0; c < (1ull << width); ++c) {
    mxt::context() = mxt::fmt("decode code=0x%llx", static_cast<unsigned long long>(c));
    const Decoded d = spec_decode(f, c);
    mxp_unpacked u;
    double v = 0;
    MXT_EQ(mxp_decode(&f, c, &u), MXP_OK);
    MXT_EQ(mxp_to_double(&f, c, &v), MXP_OK);
    MXT_EQ(static_cast<int>(u.cls), d.cls);
    const bool excluded = f.kind == MXP_KIND_INT && f.int_symmetric && f.has_sign &&
                          f.int_encoding == MXP_INT_TWOS_COMPLEMENT && c == (1ull << (width - 1));
    if (d.cls != 3 && !excluded) {
      MXT_EQ(v, d.v);
      MXT_EQ(std::signbit(v), std::signbit(d.v));
      uint64_t back = ~0ull;
      uint32_t fl = 0;
      MXT_EQ(mxp_from_double(&f, v, mxp_rounding_ieee(), &back, &fl), MXP_OK);
      MXT_EQ(back, c);
      MXT_EQ(fl, 0u);
    }
  }
  const int ovf_modes = allow_wrap ? 3 : 2;
  for (int mode = 0; mode <= MXP_RND_ODD; ++mode) {
    for (int ovf = 0; ovf < ovf_modes; ++ovf) {
      for (int ftz = 0; ftz < 2; ++ftz) {
        for (int zs = MXP_ZERO_IEEE; zs <= MXP_ZERO_POSITIVE; ++zs) {
          mxp_rounding r =
              mxp_rounding_make(static_cast<mxp_round_mode>(mode), static_cast<mxp_overflow_mode>(ovf), ftz);
          r.zero_sign = static_cast<uint8_t>(zs);
          for (double x : xs) {
            mxt::context() = mxt::fmt("x=%a mode=%d ovf=%d ftz=%d zero=%d", x, mode, ovf, ftz, zs);
            uint32_t want_fl = 0, got_fl = 0;
            uint64_t got = ~0ull;
            const uint64_t want = oracle.round(x, r, want_fl);
            MXT_EQ(mxp_from_double(&f, x, r, &got, &got_fl), MXP_OK);
            MXT_EQ(got, want);
            MXT_EQ(got_fl, want_fl);
          }
        }
      }
    }
  }
}

void sweep_float() {
  long tested = 0;
  for (unsigned e = 1; e <= 5; ++e) {
    for (unsigned m = 0; m <= 4 && e + m <= 7; ++m) {
      for (int sp = 0; sp <= MXP_SPECIALS_FNUZ; ++sp) {
        for (int sub = 0; sub < 2; ++sub) {
          for (int sgn = 0; sgn < 2; ++sgn) {
            const int std_bias = (1 << (e - 1)) - 1;
            for (int bias : {std_bias, std_bias + 2, std_bias - 3}) {
              const mxp_format f = mxp_format_float(e, m, bias, static_cast<mxp_specials>(sp), sub, sgn);
              const mxp_status st = mxp_format_check(&f);
              const bool expect_invalid =
                  (sp == MXP_SPECIALS_IEEE && m == 0) || (sp == MXP_SPECIALS_FNUZ && (!sgn || !sub));
              if (expect_invalid) {
                MXT_EQ(st, MXP_ERR_INVALID);
                continue;
              }
              if (st != MXP_OK) {
                MXT_CHECK(sp != MXP_SPECIALS_NONE && e + m == 1);
                continue;
              }
              const std::string fmt_ctx = mxt::fmt("E%uM%u bias=%d sp=%d sub=%d sign=%d", e, m, bias, sp, sub, sgn);
              const long before = mxt::failures();
              const FloatOracle oracle(f);
              check_format(f, oracle, float_inputs(oracle), false);
              if (mxt::failures() != before) std::fprintf(stderr, "  ^ format %s\n", fmt_ctx.c_str());
              ++tested;
            }
          }
        }
      }
    }
  }
  std::printf("float formats tested: %ld\n", tested);
}

void sweep_int() {
  long tested = 0;
  for (unsigned w = 1; w <= 8; ++w) {
    for (int sgn = 0; sgn < 2; ++sgn) {
      for (int enc = 0; enc < 2; ++enc) {
        for (int sym = 0; sym < 2; ++sym) {
          for (int lsb : {-3, 0, 2}) {
            if (sgn && w < 2) continue;
            if (!sgn && (enc || sym)) continue;
            const mxp_format f = mxp_format_int(w, lsb, sgn, static_cast<mxp_int_encoding>(enc), sym);
            MXT_EQ(mxp_format_check(&f), MXP_OK);
            const IntOracle oracle(f);
            const long before = mxt::failures();
            check_format(f, oracle, int_inputs(oracle), !sgn || enc == MXP_INT_TWOS_COMPLEMENT);
            if (mxt::failures() != before) {
              std::fprintf(stderr, "  ^ format INT w=%u sign=%d enc=%d sym=%d lsb=%d\n", w, sgn, enc, sym, lsb);
            }
            ++tested;
          }
        }
      }
    }
  }
  std::printf("int formats tested: %ld\n", tested);
}

void ocp_presets() {
  const mxp_format presets[] = {mxp_fmt_ocp_e5m2(), mxp_fmt_ocp_e4m3(), mxp_fmt_ocp_e3m2(), mxp_fmt_ocp_e2m3(),
                                mxp_fmt_ocp_e2m1(), mxp_fmt_ocp_e8m0(), mxp_fmt_e4m3fnuz(), mxp_fmt_e5m2fnuz()};
  for (const mxp_format& f : presets) {
    const FloatOracle oracle(f);
    check_format(f, oracle, float_inputs(oracle), false);
  }
  const mxp_format int8 = mxp_fmt_ocp_int8();
  check_format(int8, IntOracle(int8), int_inputs(IntOracle(int8)), false);
}

}  // namespace

int main() {
  ocp_presets();
  sweep_float();
  sweep_int();
  mxt::context().clear();
  return mxt::report("test_round_exhaustive");
}
