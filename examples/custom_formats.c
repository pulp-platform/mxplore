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

#include "mxplore/mxplore.h"

static void describe(const char* name, mxp_format f) {
  mxp_format_props p;
  const mxp_status st = mxp_format_get_props(&f, &p);
  if (st != MXP_OK) {
    printf("%-24s rejected: %s\n", name, mxp_status_string(st));
    return;
  }
  printf("%-24s %2u bits, p=%u, max=%-12g min=%-12g zero=%d -0=%d inf=%d nan=%d\n", name, p.width, p.precision,
         p.max_value, p.min_value, p.has_zero, p.has_neg_zero, p.has_inf, p.has_nan);
}

int main(void) {
  const mxp_format e3m3 = mxp_format_float(3, 3, 4, MXP_SPECIALS_FN, 1, 1);
  const mxp_format ue5m3 = mxp_format_float(5, 3, 15, MXP_SPECIALS_FN, 1, 0);
  const mxp_format int6 = mxp_format_int(6, -4, 1, MXP_INT_SIGN_MAGNITUDE, 0);
  describe("E3M3 (FN, bias 4)", e3m3);
  describe("UE5M3 scale", ue5m3);
  describe("INT6 sign-magnitude", int6);
  describe("E4M0 IEEE (invalid)", mxp_format_float(4, 0, 7, MXP_SPECIALS_IEEE, 1, 1));

  mxp_block_format bf;
  bf.elem = e3m3;
  bf.scale = ue5m3;
  bf.block_size = 16;
  mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  cfg.scale_rule = MXP_SCALE_NO_CLIP;
  double x[16], y[16];
  uint8_t elems[32], scales[4];
  uint64_t scale_code;
  unsigned i;
  for (i = 0; i < 16; ++i) x[i] = 0.3 * i - 2.1;
  if (mxp_quantize_f64(&bf, &cfg, x, 16, elems, sizeof elems, scales, sizeof scales, NULL) != MXP_OK) return 1;
  if (mxp_dequantize_f64(&bf, elems, scales, 16, y, NULL) != MXP_OK) return 1;
  scale_code = scales[0];
  double scale_value;
  mxp_to_double(&ue5m3, scale_code, &scale_value);
  printf("block E3M3 x UE5M3 (k=16, no-clip rule): scale 0x%02x = %g\n", (unsigned)scale_code, scale_value);
  for (i = 0; i < 16; i += 5) printf("  %7.3f -> %7.4f\n", x[i], y[i]);
  return 0;
}
