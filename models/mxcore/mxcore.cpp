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

#include "mxcore/mxcore.h"

#include "mxdotp/mxdotp_core.hpp"

namespace {

constexpr int kAboveWindow = 72;
constexpr unsigned kBlock = 32;

struct OutFormat {
  int emax, emin, bias;
  unsigned man;
  uint8_t ovf, nan;
};

const OutFormat kOut[3] = {{15, -14, 15, 2, 0x7B, 0x7D}, {8, -6, 7, 3, 0x7E, 0x7F}, {2, 0, 1, 1, 0x07, 0x00}};

uint8_t element(const OutFormat& f, bool fp4, uint8_t scale, uint32_t x) {
  const uint32_t e = (x >> 23) & 0xFF, m = x & 0x7FFFFF;
  const uint8_t sign = static_cast<uint8_t>(x >> 31) << (fp4 ? 3 : 7);
  if (e == 0xFF) return sign | (m ? f.nan : f.ovf);
  if (e == 0 && m == 0) return sign;
  const int se = (e ? static_cast<int>(e) : 1) - 127 - (static_cast<int>(scale) - 127);
  if (se > f.emax) return sign | f.ovf;
  const uint32_t full = e ? (1u << 23) | m : m;
  const int raw = f.emin - se, shift = raw <= 0 ? 0 : (raw > 24 ? 24 : raw);
  const uint32_t sh = full >> shift, keep = 24 - (f.man + 1);
  uint32_t rm = sh >> keep;
  const bool guard = (sh >> (keep - 1)) & 1, sticky = (sh & ((1u << (keep - 1)) - 1)) != 0;
  rm += (guard && (sticky || (rm & 1))) ? 1 : 0;
  const uint32_t lead = 1u << f.man;
  if (shift == 0) {
    const int fe = se + f.bias + static_cast<int>((rm >> (f.man + 1)) & 1);
    const uint32_t frac = rm & (lead - 1);
    const bool reserved = fp4 ? fe > f.emax + f.bias : f.man == 3 ? (fe > 15 || (fe == 15 && frac == 7)) : fe >= 31;
    if (reserved) return sign | f.ovf;
    return sign | static_cast<uint8_t>((static_cast<uint32_t>(fe) << f.man) | frac);
  }
  if (rm & lead) return sign | static_cast<uint8_t>(lead);
  return sign | static_cast<uint8_t>(rm & (lead - 1));
}

}  // namespace

extern "C" mxp_status mxp_mxcore_dotp(mxp_mxcore_src src, mxp_round_mode mode, const uint32_t* a, const uint32_t* b,
                                      uint8_t scale_a, uint8_t scale_b, uint32_t acc, uint32_t* result) {
  if (!a || !b || !result) return MXP_ERR_NULL;
  if (src > MXP_MXCORE_FP4 || mode > MXP_RND_ODD) return MXP_ERR_INVALID;
  const mxp_mxdotp_src s = src == MXP_MXCORE_FP8      ? MXP_MXDOTP_FP8
                           : src == MXP_MXCORE_FP8ALT ? MXP_MXDOTP_FP8ALT
                                                      : MXP_MXDOTP_FP4;
  return mxp_models::mxdotp_compute(s, false, mode, a, b, src == MXP_MXCORE_FP4 ? 64 : 32, kAboveWindow, scale_a,
                                    scale_b, acc, result, nullptr);
}

extern "C" mxp_status mxp_mxcore_quantize(mxp_mxcore_out fmt, int poison, const uint32_t* fp32, uint8_t* elems,
                                          uint8_t* scale) {
  if (!fp32 || !elems || !scale) return MXP_ERR_NULL;
  if (fmt > MXP_MXCORE_OUT_E2M1) return MXP_ERR_INVALID;
  const OutFormat& f = kOut[fmt];
  const bool fp4 = fmt == MXP_MXCORE_OUT_E2M1;
  uint32_t e_max = 0;
  bool special = false;
  for (unsigned i = 0; i < kBlock; ++i) {
    const uint32_t e = (fp32[i] >> 23) & 0xFF;
    e_max = e > e_max ? e : e_max;
    special = special || e == 0xFF;
  }
  const int scaled = static_cast<int>(e_max) - 127 - f.emax;
  const bool overflow = scaled > 127;
  *scale = static_cast<uint8_t>(overflow ? 254 : scaled < -127 ? 0 : scaled + 127);
  const bool poisoned = poison && (overflow || special);
  for (unsigned i = 0; i < kBlock; ++i) {
    elems[i] = poisoned ? (fp4 ? 0 : static_cast<uint8_t>(f.nan)) : element(f, fp4, *scale, fp32[i]);
  }
  if (poisoned && fp4) *scale = 0xFF;
  return MXP_OK;
}

extern "C" uint16_t mxp_mxcore_to_bf16(uint32_t fp32) {
  if (((fp32 >> 23) & 0xFF) == 0xFF && (fp32 & 0x7FFFFF))
    return static_cast<uint16_t>(((fp32 >> 16) & 0x8000) | 0x7FC0);
  return static_cast<uint16_t>((fp32 + 0x7FFFu + ((fp32 >> 16) & 1)) >> 16);
}
