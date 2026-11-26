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

#include <stdio.h>
#include <string.h>

#include "mxplore/mxplore.h"

enum { N = 256 };

static uint32_t lcg(uint32_t* s) {
  *s = *s * 1664525u + 1013904223u;
  return *s >> 8;
}

static double as_double(uint64_t f32_code) {
  float f;
  uint32_t b = (uint32_t)f32_code;
  memcpy(&f, &b, sizeof f);
  return f;
}

int main(void) {
  const mxp_block_format bf = mxp_bfmt_ocp_mxfp8_e4m3();
  const mxp_format b32 = mxp_fmt_binary32();
  uint32_t ea[N], eb[N], sa[N / 32], sb[N / 32], seed = 42;
  uint8_t pea[N], peb[N], psa[N / 32], psb[N / 32];
  unsigned i;
  for (i = 0; i < N; ++i) {
    ea[i] = lcg(&seed) & 0xFF;
    eb[i] = lcg(&seed) & 0xFF;
    if ((ea[i] & 0x7F) == 0x7F) ea[i] ^= 1;
    if ((eb[i] & 0x7F) == 0x7F) eb[i] ^= 1;
  }
  for (i = 0; i < N / 32; ++i) {
    sa[i] = 127 + (lcg(&seed) % 41) - 20;
    sb[i] = 127 + (lcg(&seed) % 41) - 20;
  }
  mxp_pack(8, ea, N, pea, sizeof pea);
  mxp_pack(8, eb, N, peb, sizeof peb);
  mxp_pack(8, sa, N / 32, psa, sizeof psa);
  mxp_pack(8, sb, N / 32, psb, sizeof psb);
  const mxp_mx_operand a = {&bf, pea, psa}, b = {&bf, peb, psb};

  uint64_t exact = 0;
  if (mxp_dot_exact(&a, &b, N, NULL, 0, &b32, mxp_rounding_ieee(), &exact, NULL) != MXP_OK) return 1;
  printf("tier 1  exact reference (one rounding)    : 0x%08x  %.9g\n", (unsigned)exact, as_double(exact));

  const uint32_t groups[] = {32, 8, 1};
  for (i = 0; i < 3; ++i) {
    mxp_datapath dp = {0};
    uint64_t acc = 0;
    dp.acc = b32;
    dp.acc_rounding = mxp_rounding_ieee();
    dp.group = groups[i];
    if (mxp_dot_datapath(&dp, &a, &b, N, 0, &acc, NULL) != MXP_OK) return 1;
    printf("tier 2  FP32 accumulator, %2u products/step: 0x%08x  %.9g  (%+d ulp)\n", groups[i], (unsigned)acc,
           as_double(acc), (int)((int32_t)acc - (int32_t)exact));
  }
  printf("tier 3  hardware models: models/ (cvfpu MXDOTP, MANTA, MXCore), validated against their RTL\n");
  return 0;
}
