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

#ifndef MXPLORE_SRC_EXACT_SUM_HPP
#define MXPLORE_SRC_EXACT_SUM_HPP

#include <algorithm>

#include "core.hpp"

namespace mxp {

struct WideBits {
  const uint64_t* a;
  int n;
  int base;
  int top_index;

  int top() const { return base + top_index; }
  uint64_t window(int lsb) const {
    const int i = lsb - base;
    if (i < 0) return i <= -64 ? 0 : a[0] << -i;
    const int limb = i >> 6;
    const int off = i & 63;
    if (limb >= n) return 0;
    uint64_t w = a[limb] >> off;
    if (off && limb + 1 < n) w |= a[limb + 1] << (64 - off);
    return w;
  }
  bool at_or_above(int e) const { return top() >= e; }
  bool bit(int e) const {
    const int i = e - base;
    return i >= 0 && i < 64 * n && ((a[i >> 6] >> (i & 63)) & 1);
  }
  bool below(int e) const {
    const int i = e - base;
    if (i <= 0) return false;
    if (i >= 64 * n) return true;
    const int limb = i >> 6;
    for (int j = 0; j < limb; ++j) {
      if (a[j]) return true;
    }
    return (a[limb] & low_mask(i & 63)) != 0;
  }
};

// Exact fixed-point sum of signed terms with special-value and signed-zero tracking.
class ExactSum {
 public:
  static constexpr int kLimbs = 80;

  bool init(int lsb, int bound) {
    const long span = std::max(1L, static_cast<long>(bound) - lsb);
    if (span / 64 + 2 > kLimbs) return false;
    n_ = static_cast<int>(span / 64 + 2);
    base_ = lsb;
    std::fill(pos_, pos_ + n_, 0);
    std::fill(neg_, neg_ + n_, 0);
    nan_ = inf_pos_ = inf_neg_ = invalid_ = false;
    nonzero_ = pos_zero_ = neg_zero_ = false;
    return true;
  }

  void add_product(const Value* f, int count) {
    bool nan = false, inf = false, zero = false, s = false;
    uint64_t sig = 1;
    int exp = 0;
    for (int k = 0; k < count; ++k) {
      switch (f[k].cls) {
        case MXP_CLASS_NAN:
          nan = true;
          break;
        case MXP_CLASS_INF:
          inf = true;
          break;
        case MXP_CLASS_ZERO:
          zero = true;
          break;
        default:
          sig *= f[k].sig;
          exp += f[k].exp;
      }
      s ^= f[k].sign;
    }
    if (nan || (inf && zero)) {
      nan_ = true;
      invalid_ |= !nan;
    } else if (inf) {
      (s ? inf_neg_ : inf_pos_) = true;
    } else if (zero) {
      (s ? neg_zero_ : pos_zero_) = true;
    } else {
      nonzero_ = true;
      add_mag(s ? neg_ : pos_, sig, exp);
    }
  }

  void add(const Value& v) { add_product(&v, 1); }

  uint64_t round(const Info& out, const mxp_rounding& r, uint32_t& flags) {
    const bool inf_clash = inf_pos_ && inf_neg_;
    if (invalid_ || inf_clash) flags |= MXP_FLAG_INVALID;
    if (nan_ || inf_clash) return round_special(out, MXP_CLASS_NAN, false, r, flags);
    if (inf_pos_ || inf_neg_) return round_special(out, MXP_CLASS_INF, inf_neg_, r, flags);
    int c = 0;
    for (int i = n_ - 1; i >= 0 && c == 0; --i) {
      if (pos_[i] != neg_[i]) c = pos_[i] > neg_[i] ? 1 : -1;
    }
    if (c == 0) {
      const bool s = (!nonzero_ && !(pos_zero_ && neg_zero_)) ? neg_zero_ : r.mode == MXP_RND_DOWN;
      return round_special(out, MXP_CLASS_ZERO, s, r, flags);
    }
    const uint64_t* x = c > 0 ? pos_ : neg_;
    const uint64_t* y = c > 0 ? neg_ : pos_;
    uint64_t borrow = 0;
    int top = 0;
    for (int i = 0; i < n_; ++i) {
      const uint64_t d = x[i] - y[i];
      mag_[i] = d - borrow;
      borrow = (x[i] < y[i]) || (d < borrow);
      if (mag_[i]) top = 64 * i + bitlen(mag_[i]) - 1;
    }
    return round_finite(out, c < 0, WideBits{mag_, n_, base_, top}, r, flags);
  }

 private:
  void add_mag(uint64_t* acc, uint64_t sig, int exp) {
    const int i = exp - base_;
    const int limb = i >> 6;
    const int off = i & 63;
    carry_in(acc, limb, sig << off);
    if (off) carry_in(acc, limb + 1, sig >> (64 - off));
  }

  void carry_in(uint64_t* acc, int limb, uint64_t v) {
    while (v && limb < n_) {
      const uint64_t s = acc[limb] + v;
      v = s < v ? 1 : 0;
      acc[limb++] = s;
    }
  }

  int n_ = 0;
  int base_ = 0;
  bool nan_ = false, inf_pos_ = false, inf_neg_ = false, invalid_ = false;
  bool nonzero_ = false, pos_zero_ = false, neg_zero_ = false;
  uint64_t pos_[kLimbs];
  uint64_t neg_[kLimbs];
  uint64_t mag_[kLimbs];
};

}  // namespace mxp

#endif
