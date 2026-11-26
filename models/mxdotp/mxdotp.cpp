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

#include "mxdotp/mxdotp_core.hpp"

namespace {

constexpr size_t kMaxElems = 16;
constexpr size_t kMaxBytes = 64;
constexpr int kAboveWindow = 70;
constexpr int kBelowWindow = -24;

struct Class {
  bool nan, snan, inf, zero, sign;
  int exp;
};

Class classify_acc(uint32_t code, bool bf16) {
  const unsigned m = bf16 ? 7 : 23;
  const uint32_t man = code & ((1u << m) - 1);
  const int e = static_cast<int>((code >> m) & 0xFF);
  Class c{};
  c.nan = e == 0xFF && man != 0;
  c.snan = c.nan && !((man >> (m - 1)) & 1);
  c.inf = e == 0xFF && man == 0;
  c.zero = e == 0 && man == 0;
  c.sign = (code >> (bf16 ? 15 : 31)) & 1;
  c.exp = e + (e == 0 && man != 0 ? 1 : 0);
  return c;
}

Class classify_elem(mxp_mxdotp_src src, uint32_t code) {
  Class c{};
  c.sign = (code >> 7) & 1;
  c.zero = (code & 0x7F) == 0;
  if (src == MXP_MXDOTP_FP8 && ((code >> 2) & 0x1F) == 0x1F) {
    c.nan = (code & 3) != 0;
    c.snan = (code & 3) == 1;
    c.inf = !c.nan;
  }
  if (src == MXP_MXDOTP_FP8ALT) c.nan = (code & 0x7F) == 0x7F;
  return c;
}

bool special_result(mxp_mxdotp_src src, bool bf16, const uint32_t* a, const uint32_t* b, size_t n, uint8_t scale_a,
                    uint8_t scale_b, const Class& d, uint32_t* result, uint32_t* flags) {
  bool produced = false, nan = d.nan || scale_a == 0xFF || scale_b == 0xFF, snan = d.snan;
  bool pos = d.inf && !d.sign, neg = d.inf && d.sign;
  if (src == MXP_MXDOTP_FP8 || src == MXP_MXDOTP_FP8ALT) {
    for (size_t i = 0; i < n; ++i) {
      const Class x = classify_elem(src, a[i]), y = classify_elem(src, b[i]);
      produced = produced || (x.inf && y.zero) || (y.inf && x.zero);
      nan = nan || x.nan || y.nan;
      snan = snan || x.snan || y.snan;
      if (x.inf || y.inf) (x.sign != y.sign ? neg : pos) = true;
    }
  }
  if (!produced && !nan && !pos && !neg) return false;
  const bool invalid = produced || (nan ? snan : pos && neg);
  if (produced || nan || (pos && neg)) {
    *result = bf16 ? 0x7FC0u : 0x7FC00000u;
  } else {
    *result = bf16 ? (neg ? 0xFF80u : 0x7F80u) : (neg ? 0xFF800000u : 0x7F800000u);
  }
  if (flags) *flags = invalid ? static_cast<uint32_t>(MXP_FLAG_INVALID) : 0u;
  return true;
}

}  // namespace

extern "C" mxp_format mxp_mxdotp_elem_format(mxp_mxdotp_src src) {
  switch (src) {
    case MXP_MXDOTP_FP8:
      return mxp_fmt_ocp_e5m2();
    case MXP_MXDOTP_FP8ALT:
      return mxp_fmt_ocp_e4m3();
    case MXP_MXDOTP_FP6:
      return mxp_fmt_ocp_e3m2();
    case MXP_MXDOTP_FP6ALT:
      return mxp_fmt_ocp_e2m3();
    case MXP_MXDOTP_FP4:
      return mxp_fmt_ocp_e2m1();
    default:
      return mxp_format_int(8, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0);
  }
}

mxp_status mxp_models::mxdotp_compute(mxp_mxdotp_src src, bool bf16, mxp_round_mode mode, const uint32_t* a,
                                      const uint32_t* b, size_t n, int above_window, uint8_t scale_a, uint8_t scale_b,
                                      uint32_t acc, uint32_t* result, uint32_t* flags) {
  const uint32_t acc_code = bf16 ? acc & 0xFFFFu : acc;
  const mxp_format ef = mxp_mxdotp_elem_format(src);
  const unsigned w = mxp_format_width(&ef);
  const mxp_block_format bf{ef, mxp_fmt_ocp_e8m0(), static_cast<uint32_t>(n)};
  uint8_t pa[kMaxBytes] = {}, pb[kMaxBytes] = {};
  mxp_status st = mxp_pack(w, a, n, pa, sizeof pa);
  if (st == MXP_OK) st = mxp_pack(w, b, n, pb, sizeof pb);
  if (st != MXP_OK) return st;
  const mxp_mx_operand x{&bf, pa, &scale_a}, y{&bf, pb, &scale_b};
  const Class d = classify_acc(acc_code, bf16);
  if (special_result(src, bf16, a, b, n, scale_a, scale_b, d, result, flags)) return MXP_OK;

  const mxp_format f64 = mxp_fmt_binary64();
  uint64_t sop = 0;
  st = mxp_dot_exact(&x, &y, n, &f64, 0, &f64, mxp_rounding_ieee(), &sop, nullptr);
  if (st != MXP_OK) return st;
  const bool sop_zero = (sop << 1) == 0;
  const int shift = d.exp - scale_a - scale_b + 138;
  if (shift > above_window || (shift < kBelowWindow && sop_zero)) {
    *result = acc_code;
    if (flags) *flags = sop_zero ? 0u : static_cast<uint32_t>(MXP_FLAG_INEXACT);
    return MXP_OK;
  }

  mxp_datapath dp{};
  dp.acc = bf16 ? mxp_fmt_bfloat16() : mxp_fmt_binary32();
  dp.acc_rounding = mxp_rounding_make(mode, MXP_OVF_SPECIAL, 0);
  dp.group = static_cast<uint32_t>(n);
  uint64_t out = 0;
  uint32_t fl = 0;
  st = mxp_dot_datapath(&dp, &x, &y, n, acc_code, &out, &fl);
  if (st != MXP_OK) return st;
  const uint32_t sign = bf16 ? 0x8000u : 0x80000000u, exp_mask = bf16 ? 0x7F80u : 0x7F800000u;
  if ((out & ~static_cast<uint64_t>(sign)) == 0 && !(fl & MXP_FLAG_INEXACT)) out = 0;
  if (out & exp_mask) fl &= ~static_cast<uint32_t>(MXP_FLAG_UNDERFLOW);
  *result = static_cast<uint32_t>(out);
  if (flags) *flags = fl;
  return MXP_OK;
}

extern "C" mxp_status mxp_mxdotp(mxp_mxdotp_src src, mxp_mxdotp_dst dst, mxp_round_mode mode, const uint32_t* a,
                                 const uint32_t* b, size_t n, uint8_t scale_a, uint8_t scale_b, uint32_t acc,
                                 uint32_t* result, uint32_t* flags) {
  if (!a || !b || !result) return MXP_ERR_NULL;
  if (src > MXP_MXDOTP_INT8 || dst > MXP_MXDOTP_BF16 || mode > MXP_RND_ODD || n == 0 || n > kMaxElems) {
    return MXP_ERR_INVALID;
  }
  return mxp_models::mxdotp_compute(src, dst == MXP_MXDOTP_BF16, mode, a, b, n, kAboveWindow, scale_a, scale_b, acc,
                                    result, flags);
}
