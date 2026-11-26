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

#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

#include "harness.hpp"
#include "mxplore/format.h"

namespace {

const double kDenormMin = static_cast<double>(std::numeric_limits<float>::denorm_min());

uint32_t f32_bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, sizeof b);
  return b;
}

float bits_f32(uint32_t b) {
  float f;
  std::memcpy(&f, &b, sizeof f);
  return f;
}

double bits_f64(uint64_t b) {
  double d;
  std::memcpy(&d, &b, sizeof d);
  return d;
}

uint32_t host_to_f32(double x) {
  volatile double vx = x;
  const float f = static_cast<float>(vx);
  return f32_bits(f);
}

std::vector<double> samples(std::mt19937_64& rng) {
  std::vector<double> xs = {0.0,
                            -0.0,
                            FLT_MAX,
                            -FLT_MAX,
                            FLT_MIN,
                            kDenormMin,
                            kDenormMin / 2,
                            kDenormMin * 1.5,
                            kDenormMin * 0.5000001,
                            HUGE_VAL,
                            -HUGE_VAL,
                            1e300,
                            5e-324};
  const double half_ulp_max = std::ldexp(1.0, 127 - 24);
  xs.push_back(static_cast<double>(FLT_MAX) + half_ulp_max);
  xs.push_back(std::nextafter(static_cast<double>(FLT_MAX) + half_ulp_max, 0.0));
  xs.push_back(std::nextafter(static_cast<double>(FLT_MAX) + half_ulp_max, 1e300));
  std::uniform_int_distribution<uint64_t> u64;
  std::uniform_int_distribution<uint32_t> u32;
  std::uniform_int_distribution<int> exp_dist(-170, 140);
  for (int i = 0; i < 200000; ++i) xs.push_back(bits_f64(u64(rng)));
  for (int i = 0; i < 200000; ++i) {
    const double m = 1.0 + std::ldexp(static_cast<double>(u64(rng) >> 12), -52);
    xs.push_back((i & 1 ? -1 : 1) * std::ldexp(m, exp_dist(rng)));
  }
  for (int i = 0; i < 200000; ++i) {
    const float f = bits_f32(u32(rng));
    if (!std::isfinite(f)) continue;
    const double d = f;
    const double up = static_cast<double>(std::nextafter(f, HUGE_VALF));
    const double mid = d + (up - d) / 2;
    for (double x : {d, mid, std::nextafter(mid, -1e308), std::nextafter(mid, 1e308), std::nextafter(d, -1e308),
                     std::nextafter(d, 1e308)}) {
      xs.push_back(x);
    }
  }
  return xs;
}

void binary32_vs_host(const std::vector<double>& xs) {
  const mxp_format b32 = mxp_fmt_binary32();
  const struct {
    int fe;
    mxp_round_mode mode;
  } modes[] = {{FE_TONEAREST, MXP_RND_NEAREST_EVEN},
               {FE_TOWARDZERO, MXP_RND_TOWARD_ZERO},
               {FE_UPWARD, MXP_RND_UP},
               {FE_DOWNWARD, MXP_RND_DOWN}};
  for (const auto& m : modes) {
    MXT_EQ(std::fesetround(m.fe), 0);
    const mxp_rounding r = mxp_rounding_make(m.mode, MXP_OVF_SPECIAL, 0);
    for (double x : xs) {
      std::feclearexcept(FE_ALL_EXCEPT);
      const uint32_t want = host_to_f32(x);
      const bool host_inexact = std::fetestexcept(FE_INEXACT) != 0;
      const bool host_overflow = std::fetestexcept(FE_OVERFLOW) != 0;
      uint64_t got = 0;
      uint32_t fl = 0;
      mxt::context() = mxt::fmt("x=%a mode=%d", x, static_cast<int>(m.mode));
      MXT_EQ(mxp_from_double(&b32, x, r, &got, &fl), MXP_OK);
      if (std::isnan(x)) {
        MXT_EQ(got, 0x7FC00000u);
        continue;
      }
      MXT_EQ(static_cast<uint32_t>(got), want);
      MXT_EQ((fl & MXP_FLAG_INEXACT) != 0, host_inexact);
      MXT_EQ((fl & MXP_FLAG_OVERFLOW) != 0, host_overflow);
    }
  }
  std::fesetround(FE_TONEAREST);
}

void binary32_decode(std::mt19937_64& rng) {
  const mxp_format b32 = mxp_fmt_binary32();
  std::uniform_int_distribution<uint32_t> u32;
  for (int i = 0; i < 300000; ++i) {
    const uint32_t c = i < 64 ? (i < 32 ? 0x7F800000u + i - 16 : 0x00000000u + i - 32) : u32(rng);
    double d = 0;
    mxt::context() = mxt::fmt("code=0x%08x", c);
    MXT_EQ(mxp_to_double(&b32, c, &d), MXP_OK);
    const double want = static_cast<double>(bits_f32(c));
    if (std::isnan(want)) {
      MXT_CHECK(std::isnan(d));
    } else {
      MXT_EQ(d, want);
      MXT_EQ(std::signbit(d), std::signbit(want));
    }
  }
}

void bfloat16_vs_bit_trick(std::mt19937_64& rng) {
  const mxp_format bf16 = mxp_fmt_bfloat16();
  std::uniform_int_distribution<uint32_t> u32;
  for (int i = 0; i < 300000; ++i) {
    const uint32_t b = u32(rng);
    const float f = bits_f32(b);
    if (std::isnan(f)) continue;
    const uint32_t want = (b + 0x7FFFu + ((b >> 16) & 1u)) >> 16;
    uint64_t got = 0;
    mxt::context() = mxt::fmt("f=%a", static_cast<double>(f));
    MXT_EQ(mxp_from_double(&bf16, f, mxp_rounding_ieee(), &got, nullptr), MXP_OK);
    MXT_EQ(static_cast<uint32_t>(got), want & 0xFFFFu);
  }
}

#if defined(MXP_HAVE_FLOAT16)
void binary16_vs_host(const std::vector<double>& xs) {
  const mxp_format b16 = mxp_fmt_binary16();
  for (uint32_t c = 0; c < 0x10000; ++c) {
    _Float16 h;
    const uint16_t c16 = static_cast<uint16_t>(c);
    std::memcpy(&h, &c16, sizeof h);
    const double want = static_cast<double>(h);
    double d = 0;
    mxt::context() = mxt::fmt("code=0x%04x", c);
    MXT_EQ(mxp_to_double(&b16, c, &d), MXP_OK);
    if (std::isnan(want)) {
      MXT_CHECK(std::isnan(d));
    } else {
      MXT_EQ(d, want);
      MXT_EQ(std::signbit(d), std::signbit(want));
    }
  }
  for (double x : xs) {
    if (std::isnan(x)) continue;
    volatile double vx = x;
    const _Float16 h = static_cast<_Float16>(vx);
    uint16_t want;
    std::memcpy(&want, &h, sizeof want);
    uint64_t got = 0;
    mxt::context() = mxt::fmt("x=%a", x);
    MXT_EQ(mxp_from_double(&b16, x, mxp_rounding_ieee(), &got, nullptr), MXP_OK);
    MXT_EQ(static_cast<uint32_t>(got), static_cast<uint32_t>(want));
  }
  std::printf("binary16 compared against host _Float16\n");
}
#endif

}  // namespace

int main() {
  std::mt19937_64 rng(20261117);
  const std::vector<double> xs = samples(rng);
  binary32_vs_host(xs);
  binary32_decode(rng);
  bfloat16_vs_bit_trick(rng);
#if defined(MXP_HAVE_FLOAT16)
  std::vector<double> small(xs.begin(), xs.begin() + 400000);
  binary16_vs_host(small);
#endif
  mxt::context().clear();
  return mxt::report("test_host_fp");
}
