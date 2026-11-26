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

#include "manta/manta.h"

#include <algorithm>
#include <vector>

namespace {

constexpr long kPsumHalf = 1L << 20;
constexpr unsigned kLanes = 32;

mxp_rounding fp32_rounding() {
  mxp_rounding r = mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SATURATE, 1);
  r.zero_sign = MXP_ZERO_POSITIVE;
  return r;
}

}  // namespace

extern "C" mxp_status mxp_manta_dot(const int8_t* a, const int8_t* b, size_t n, uint32_t block_size,
                                    const uint8_t* scale_a, const uint8_t* scale_b, uint32_t acc_in,
                                    uint32_t* acc_out) {
  if (!a || !b || !scale_a || !scale_b || !acc_out) return MXP_ERR_NULL;
  if (block_size < 8 || block_size > 255 || n == 0 || n % block_size != 0) return MXP_ERR_INVALID;
  if (((acc_in >> 23) & 0xFF) == 0xFF) {
    *acc_out = (acc_in & 0x7FFFFF) ? 0x7FC00000u : acc_in;
    return MXP_OK;
  }
  const size_t blocks = n / block_size;
  std::vector<uint32_t> sums(blocks), ones(blocks, 1);
  for (size_t g = 0; g < blocks; ++g) {
    long s = 0;
    for (size_t i = g * block_size; i < (g + 1) * block_size; ++i) s += long{a[i]} * long{b[i]};
    const long m = 2 * kPsumHalf, wrapped = ((s + kPsumHalf) % m + m) % m - kPsumHalf;
    sums[g] = static_cast<uint32_t>(wrapped) & 0x1FFFFFu;
  }
  const mxp_block_format bf{mxp_format_int(21, 0, 1, MXP_INT_TWOS_COMPLEMENT, 0),
                            mxp_format_float(8, 0, 127, MXP_SPECIALS_NONE, 0, 0), 1};
  std::vector<uint8_t> ps(mxp_packed_bytes(21, blocks)), po(ps.size());
  mxp_status st = mxp_pack(21, sums.data(), blocks, ps.data(), ps.size());
  if (st == MXP_OK) st = mxp_pack(21, ones.data(), blocks, po.data(), po.size());
  if (st != MXP_OK) return st;
  const mxp_mx_operand x{&bf, ps.data(), scale_a}, y{&bf, po.data(), scale_b};
  mxp_datapath dp{};
  dp.acc = mxp_fmt_binary32();
  dp.acc_rounding = fp32_rounding();
  dp.group = 1;
  dp.round_groups = 1;
  dp.group_fmt = mxp_fmt_binary32();
  dp.group_rounding = fp32_rounding();
  dp.daz = 1;
  uint64_t out = 0;
  st = mxp_dot_datapath(&dp, &x, &y, blocks, acc_in, &out, nullptr);
  if (st == MXP_OK) *acc_out = static_cast<uint32_t>(out);
  return st;
}

extern "C" uint16_t mxp_manta_to_bf16(uint32_t fp32) {
  if (((fp32 >> 23) & 0xFF) == 0xFF) return static_cast<uint16_t>(fp32 >> 16);
  const mxp_format f32 = mxp_fmt_binary32(), bf16 = mxp_fmt_bfloat16();
  uint64_t out = 0;
  mxp_convert(&f32, fp32, &bf16, mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SATURATE, 0), &out, nullptr);
  return static_cast<uint16_t>(out);
}

extern "C" mxp_status mxp_manta_quantize(const uint16_t* bf16, int8_t* elems, uint8_t* scale) {
  if (!bf16 || !elems || !scale) return MXP_ERR_NULL;
  unsigned e_max = 0;
  for (unsigned i = 0; i < kLanes; ++i) e_max = std::max(e_max, (bf16[i] >> 7) & 0xFFu);
  const unsigned top = std::max(e_max, 6u);
  *scale = static_cast<uint8_t>(top - 6);
  for (unsigned i = 0; i < kLanes; ++i) {
    const unsigned e = (bf16[i] >> 7) & 0xFFu, sig = 0x80u | (bf16[i] & 0x7Fu), shift = top - e + 1;
    int mag = 0;
    if (e != 0 && shift < 9) {
      const unsigned kept = sig >> shift;
      const bool guard = (sig >> (shift - 1)) & 1, sticky = (sig & ((1u << (shift - 1)) - 1)) != 0;
      mag = static_cast<int>(std::min(127u, kept + ((guard && (sticky || (kept & 1))) ? 1u : 0u)));
    }
    elems[i] = static_cast<int8_t>((bf16[i] >> 15) ? -mag : mag);
  }
  return MXP_OK;
}
