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

#include <mpfr.h>

#include <cmath>
#include <cstring>

#include "dot_util.hpp"
#include "harness.hpp"

namespace {

using mxt::MxVec;

constexpr mpfr_prec_t kExactPrec = 4096;

struct Big {
  mpfr_t v;
  Big() {
    mpfr_init2(v, kExactPrec);
    mpfr_set_zero(v, 1);
  }
  ~Big() { mpfr_clear(v); }
  Big(const Big&) = delete;
  Big& operator=(const Big&) = delete;
};

void add_products(Big& acc, const MxVec& a, const MxVec& b, size_t lo, size_t hi) {
  Big t, u;
  for (size_t i = lo; i < hi; ++i) {
    mpfr_set_d(t.v, a.value(i), MPFR_RNDN);
    mpfr_set_d(u.v, b.value(i), MPFR_RNDN);
    mpfr_mul(t.v, t.v, u.v, MPFR_RNDN);
    mpfr_add(acc.v, acc.v, t.v, MPFR_RNDN);
  }
}

// Correctly rounds x to an IEEE-style binary format (precision p, normal exponents emin..emax).
double round_ieee(const mpfr_t x, int p, int emin, int emax, mpfr_rnd_t rnd) {
  if (mpfr_zero_p(x)) return mpfr_signbit(x) ? -0.0 : 0.0;
  Big r;
  if (mpfr_get_exp(x) - 1 < emin) {
    const long q = emin - (p - 1);
    mpfr_mul_2si(r.v, x, -q, MPFR_RNDN);
    mpfr_rint(r.v, r.v, rnd);
    mpfr_mul_2si(r.v, r.v, q, MPFR_RNDN);
  } else {
    mpfr_set(r.v, x, MPFR_RNDN);
    mpfr_prec_round(r.v, p, rnd);
  }
  const double mag = mpfr_get_d(r.v, MPFR_RNDN);
  const double max = std::ldexp(2.0 - std::ldexp(1.0, 1 - p), emax);
  if (std::fabs(mag) > max) {
    const bool neg = mag < 0;
    const bool to_max = rnd == MPFR_RNDZ || (rnd == MPFR_RNDU && neg) || (rnd == MPFR_RNDD && !neg);
    const double big = to_max ? max : HUGE_VAL;
    return neg ? -big : big;
  }
  if (mag == 0) return mpfr_signbit(x) ? -0.0 : 0.0;
  return mag;
}

const struct {
  mpfr_rnd_t mpfr;
  mxp_round_mode mxp;
} kModes[] = {{MPFR_RNDN, MXP_RND_NEAREST_EVEN},
              {MPFR_RNDZ, MXP_RND_TOWARD_ZERO},
              {MPFR_RNDU, MXP_RND_UP},
              {MPFR_RNDD, MXP_RND_DOWN}};

uint64_t mxp_dot(const MxVec& a, const MxVec& b, const mxp_format& out, mxp_round_mode m) {
  const mxp_mx_operand x = a.op(), y = b.op();
  uint64_t code = ~0ull;
  MXT_EQ(mxp_dot_exact(&x, &y, a.ecodes.size(), nullptr, 0, &out, mxp_rounding_make(m, MXP_OVF_SPECIAL, 0), &code,
                       nullptr),
         MXP_OK);
  return code;
}

uint64_t encode(const mxp_format& f, double v) {
  uint64_t code = ~0ull;
  uint32_t fl = 0;
  mxp_from_double(&f, v, mxp_rounding_ieee(), &code, &fl);
  MXT_EQ(fl & MXP_FLAG_INEXACT, 0u);
  return code;
}

uint64_t f32_code(float f) {
  uint32_t b;
  std::memcpy(&b, &f, sizeof b);
  return b;
}

uint64_t f64_code(double d) {
  uint64_t b;
  std::memcpy(&b, &d, sizeof b);
  return b;
}

// Exact zero sums: all-zero terms of one sign keep it, otherwise +0 (-0 when rounding down).
void fix_zero_sign(Big& s, const MxVec& a, const MxVec& b, mpfr_rnd_t rnd) {
  if (!mpfr_zero_p(s.v)) return;
  bool pos = false, neg = false, nonzero = false;
  for (size_t i = 0; i < a.ecodes.size(); ++i) {
    const double t = a.value(i) * b.value(i);
    if (t != 0)
      nonzero = true;
    else
      (std::signbit(t) ? neg : pos) = true;
  }
  const bool sign = (!nonzero && !(pos && neg)) ? neg : rnd == MPFR_RNDD;
  mpfr_set_zero(s.v, sign ? -1 : 1);
}

void check_dot(const MxVec& a, const MxVec& b) {
  Big s;
  add_products(s, a, b, 0, a.ecodes.size());
  const mxp_format b32 = mxp_fmt_binary32(), b64 = mxp_fmt_binary64();
  const mxp_format b16 = mxp_fmt_binary16(), bf16 = mxp_fmt_bfloat16();
  for (const auto& m : kModes) {
    fix_zero_sign(s, a, b, m.mpfr);
    mxt::context() =
        mxt::fmt("n=%zu mode=%d sum~%a", a.ecodes.size(), static_cast<int>(m.mxp), mpfr_get_d(s.v, MPFR_RNDN));
    MXT_EQ(mxp_dot(a, b, b32, m.mxp), f32_code(mpfr_get_flt(s.v, m.mpfr)));
    MXT_EQ(mxp_dot(a, b, b64, m.mxp), f64_code(mpfr_get_d(s.v, m.mpfr)));
    MXT_EQ(mxp_dot(a, b, b16, m.mxp), encode(b16, round_ieee(s.v, 11, -14, 15, m.mpfr)));
    MXT_EQ(mxp_dot(a, b, bf16, m.mxp), encode(bf16, round_ieee(s.v, 8, -126, 127, m.mpfr)));
  }
}

void random_dots() {
  std::mt19937 rng(5);
  const mxp_block_format fmts[] = {mxp_bfmt_ocp_mxfp8_e5m2(), mxp_bfmt_ocp_mxfp8_e4m3(), mxp_bfmt_ocp_mxfp6_e3m2(),
                                   mxp_bfmt_ocp_mxfp6_e2m3(), mxp_bfmt_ocp_mxfp4_e2m1(), mxp_bfmt_ocp_mxint8()};
  const size_t sizes[] = {1, 7, 32, 33, 100, 257};
  long cases = 0;
  for (const auto& fa : fmts) {
    for (const auto& fb : fmts) {
      for (size_t n : sizes) {
        for (int it = 0; it < 40; ++it) {
          const int lo = it % 3 == 0 ? -127 : -20, hi = it % 3 == 0 ? 127 : 20;
          const MxVec a = mxt::random_vec(fa, n, rng, lo, hi);
          MxVec b = mxt::random_vec(fb, n, rng, lo, hi);
          check_dot(a, b);
          ++cases;
        }
      }
    }
  }
  std::printf("random MPFR dot cases: %ld\n", cases);
}

void cancellation_dots() {
  std::mt19937 rng(6);
  const mxp_block_format fmts[] = {mxp_bfmt_ocp_mxfp8_e5m2(), mxp_bfmt_ocp_mxfp8_e4m3(), mxp_bfmt_ocp_mxint8()};
  for (const auto& f : fmts) {
    const unsigned sign_bit = 1u << (mxp_format_width(&f.elem) - 1);
    for (int it = 0; it < 150; ++it) {
      const size_t n = 64;
      MxVec a = mxt::random_vec(f, n, rng, -127, 127);
      MxVec b = mxt::random_vec(f, n, rng, -127, 127);
      for (size_t i = 0; i < n / 2; ++i) {
        a.ecodes[n / 2 + i] = a.ecodes[i];
        b.ecodes[n / 2 + i] = b.ecodes[i] ^ (f.elem.kind == MXP_KIND_INT ? 0 : sign_bit);
        if (f.elem.kind == MXP_KIND_INT) b.ecodes[n / 2 + i] = (256 - b.ecodes[i]) & 0xFF;
      }
      for (size_t j = 0; j < b.scodes.size() / 2; ++j) {
        a.scodes[b.scodes.size() / 2 + j] = a.scodes[j];
        b.scodes[b.scodes.size() / 2 + j] = b.scodes[j];
      }
      a.ecodes[rng() % n] = mxt::random_finite_code(f.elem, rng);
      a.pack();
      b.pack();
      check_dot(a, b);
    }
  }
}

void datapath_groups() {
  std::mt19937 rng(8);
  const mxp_block_format fmts[] = {mxp_bfmt_ocp_mxfp8_e5m2(), mxp_bfmt_ocp_mxfp4_e2m1(), mxp_bfmt_ocp_mxint8()};
  const uint32_t groups[] = {1, 3, 8, 32, 33};
  for (const auto& f : fmts) {
    for (uint32_t g : groups) {
      for (const auto& m : kModes) {
        for (int it = 0; it < 40; ++it) {
          const size_t n = 1 + rng() % 130;
          const int lo = it % 2 ? -127 : -10, hi = it % 2 ? 127 : 10;
          const MxVec a = mxt::random_vec(f, n, rng, lo, hi);
          const MxVec b = mxt::random_vec(f, n, rng, lo, hi);
          const float init =
              std::ldexp(static_cast<float>(static_cast<int>(rng() % 201) - 100), static_cast<int>(rng() % 41) - 20);
          float acc = init;
          for (size_t lo_i = 0; lo_i < n; lo_i += g) {
            Big s;
            mpfr_set_flt(s.v, acc, MPFR_RNDN);
            add_products(s, a, b, lo_i, std::min(n, lo_i + g));
            acc = mpfr_get_flt(s.v, m.mpfr);
          }
          mxp_datapath dp{};
          dp.acc = mxp_fmt_binary32();
          dp.acc_rounding = mxp_rounding_make(m.mxp, MXP_OVF_SPECIAL, 0);
          dp.group = g;
          const mxp_mx_operand x = a.op(), y = b.op();
          uint64_t got = 0;
          MXT_EQ(mxp_dot_datapath(&dp, &x, &y, n, f32_code(init), &got, nullptr), MXP_OK);
          mxt::context() = mxt::fmt("group=%u n=%zu mode=%d", g, n, static_cast<int>(m.mxp));
          if (std::isnan(acc)) {
            MXT_EQ(got, 0x7FC00000u);
          } else {
            MXT_EQ(got, f32_code(acc));
          }
        }
      }
    }
  }
}

}  // namespace

int main() {
  random_dots();
  cancellation_dots();
  datapath_groups();
  mxt::context().clear();
  return mxt::report("test_mpfr");
}
