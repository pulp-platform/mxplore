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

#include <cstdint>
#include <cstdio>
#include <random>

#include "mxcore/mxcore.h"

namespace {

const char* const kFmt[3] = {"e5m2", "e4m3", "e2m1"};

struct QState {
  explicit QState(uint64_t seed) : rng(seed) {}
  std::mt19937_64 rng;
  uint64_t blocks = 0, max_print = 0, issued = 0, printed = 0, bad_scale = 0, bad_bf16 = 0, poisoned = 0;
  uint64_t blocks_fmt[3] = {}, bad_elem[3] = {}, finite[3] = {}, vs_exact[3] = {}, vs_exact_sub[3] = {};
  uint32_t cur[32] = {};
  int fmt = 0, poison = 0;
  FILE* dump = nullptr;
  uint64_t dump_left = 0;
};

QState* q = nullptr;

uint32_t u(uint32_t n) { return std::uniform_int_distribution<uint32_t>(0, n - 1)(q->rng); }

uint32_t value(int center) {
  const uint32_t sign = u(2) << 31;
  switch (u(20)) {
    case 0:
      return sign;
    case 1:
      return sign | u(1u << 23);
    case 2:
      if (u(4) == 0) return sign | 0x7F800000u | (u(2) ? u(1u << 23) : 0u);
      break;
    default:
      break;
  }
  const int d = u(2) ? static_cast<int>(u(12)) : static_cast<int>(u(40));
  const int e = center - d < 1 ? 1 : (center - d > 254 ? 254 : center - d);
  const uint32_t m = u(4) == 0 ? (1u << u(23)) | 1u : u(1u << 23);
  return sign | static_cast<uint32_t>(e) << 23 | m;
}

uint32_t exact(int fmt, uint8_t scale, uint32_t x) {
  const mxp_format f32 = mxp_fmt_binary32();
  const mxp_format target = fmt == 0 ? mxp_fmt_ocp_e5m2() : fmt == 1 ? mxp_fmt_ocp_e4m3() : mxp_fmt_ocp_e2m1();
  mxp_unpacked v;
  mxp_decode(&f32, x, &v);
  v.exp -= static_cast<int>(scale) - 127;
  uint64_t code = 0;
  mxp_encode(&target, v, mxp_rounding_make(MXP_RND_NEAREST_EVEN, MXP_OVF_SATURATE, 0), &code, nullptr);
  return static_cast<uint32_t>(code);
}

}  // namespace

extern "C" int q_init(long long seed, long long blocks, long long max_print, const char* dump, long long dump_n) {
  delete q;
  q = new QState(static_cast<uint64_t>(seed));
  q->blocks = static_cast<uint64_t>(blocks);
  q->max_print = static_cast<uint64_t>(max_print);
  if (dump && *dump && dump_n > 0) {
    q->dump = std::fopen(dump, "w");
    q->dump_left = static_cast<uint64_t>(dump_n);
  }
  return 0;
}

extern "C" int q_next(int* fp32, int* fmt, int* poison) {
  if (q->issued >= q->blocks) return 0;
  ++q->issued;
  const int center =
      u(4) == 0 ? (u(2) ? 1 + static_cast<int>(u(20)) : 230 + static_cast<int>(u(25))) : 100 + static_cast<int>(u(60));
  q->fmt = static_cast<int>(u(3));
  q->poison = u(4) == 0;
  for (int i = 0; i < 32; ++i) {
    q->cur[i] = value(center);
    fp32[i] = static_cast<int>(q->cur[i]);
  }
  *fmt = q->fmt;
  *poison = q->poison;
  return 1;
}

extern "C" void q_check(int scale, const int* e8, const int* e4, const int* b16) {
  const int fmt = q->fmt;
  uint8_t elems[32], sc = 0;
  mxp_mxcore_quantize(static_cast<mxp_mxcore_out>(fmt), q->poison, q->cur, elems, &sc);
  bool special = false;
  for (int i = 0; i < 32; ++i) special = special || ((q->cur[i] >> 23) & 0xFF) == 0xFF;
  if (q->poison && special) ++q->poisoned;
  if (q->dump && q->dump_left) {
    --q->dump_left;
    std::fprintf(q->dump, "quant %s %d ", kFmt[fmt], q->poison);
    for (int i = 0; i < 32; ++i) std::fprintf(q->dump, "%08x", q->cur[i]);
    std::fprintf(q->dump, " %02x ", scale & 0xFF);
    for (int i = 0; i < 32; ++i) std::fprintf(q->dump, "%02x", (fmt == 2 ? e4[i] & 0xF : e8[i] & 0xFF));
    std::fputc(' ', q->dump);
    for (int i = 0; i < 32; ++i) std::fprintf(q->dump, "%04x", b16[i] & 0xFFFF);
    std::fputc('\n', q->dump);
    if (!q->dump_left) std::fclose(q->dump);
  }
  ++q->blocks_fmt[fmt];
  bool bad = false;
  if (static_cast<uint8_t>(scale) != sc) {
    ++q->bad_scale;
    bad = true;
  }
  for (int i = 0; i < 32; ++i) {
    const uint32_t rtl = static_cast<uint32_t>(fmt == 2 ? e4[i] & 0xF : e8[i] & 0xFF);
    if (rtl != elems[i]) {
      ++q->bad_elem[fmt];
      bad = true;
    }
    if (static_cast<uint16_t>(b16[i]) != mxp_mxcore_to_bf16(q->cur[i])) {
      ++q->bad_bf16;
      bad = true;
    }
    const uint32_t e = (q->cur[i] >> 23) & 0xFF, m = q->cur[i] & 0x7FFFFF;
    if (!q->poison && e != 0xFF && (e != 0 || m != 0)) {
      ++q->finite[fmt];
      const uint32_t want = exact(fmt, static_cast<uint8_t>(scale), q->cur[i]);
      if (rtl != want) {
        ++q->vs_exact[fmt];
        if (e == 0) ++q->vs_exact_sub[fmt];
        if (q->printed++ < q->max_print) {
          std::printf("EXACT %s scale=%02x x=%08x rtl=%02x exact=%02x\n", kFmt[fmt], scale, q->cur[i], rtl, want);
        }
      }
    }
  }
  if (bad && q->printed++ < q->max_print)
    std::printf("MODEL %s block %llu differs\n", kFmt[fmt], static_cast<unsigned long long>(q->issued));
}

extern "C" int q_report() {
  for (int f = 0; f < 3; ++f) {
    std::printf(
        "quant %s: %llu blocks, model element mismatches %llu, RTL vs exact OCP %llu of %llu finite elements (%llu "
        "with an FP32 subnormal input)\n",
        kFmt[f], static_cast<unsigned long long>(q->blocks_fmt[f]), static_cast<unsigned long long>(q->bad_elem[f]),
        static_cast<unsigned long long>(q->vs_exact[f]), static_cast<unsigned long long>(q->finite[f]),
        static_cast<unsigned long long>(q->vs_exact_sub[f]));
  }
  const uint64_t model_bad = q->bad_scale + q->bad_bf16 + q->bad_elem[0] + q->bad_elem[1] + q->bad_elem[2];
  std::printf("quant: %llu blocks (%llu poisoned), %llu model mismatches (scale %llu, bf16 %llu)\n",
              static_cast<unsigned long long>(q->issued), static_cast<unsigned long long>(q->poisoned),
              static_cast<unsigned long long>(model_bad), static_cast<unsigned long long>(q->bad_scale),
              static_cast<unsigned long long>(q->bad_bf16));
  std::fflush(stdout);
  return model_bad != 0;
}
