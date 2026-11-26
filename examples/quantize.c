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

static int run(const char* name, mxp_block_format bf) {
  const mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  float x[32], y[32];
  uint8_t elems[32], scales[1];
  uint32_t codes[32], flags = 0;
  unsigned i;
  for (i = 0; i < 32; ++i) x[i] = ((float)i - 15.5f) * 0.37f;
  x[3] = 9.0f;
  mxp_status st = mxp_quantize_f32(&bf, &cfg, x, 32, elems, sizeof elems, scales, sizeof scales, &flags);
  if (st == MXP_OK) st = mxp_dequantize_f32(&bf, elems, scales, 32, y, NULL);
  if (st == MXP_OK) st = mxp_unpack(mxp_format_width(&bf.elem), elems, 32, codes);
  if (st != MXP_OK) {
    printf("%s: %s\n", name, mxp_status_string(st));
    return 1;
  }
  printf("%s: scale code 0x%02x, flags inexact=%d overflow=%d underflow=%d\n", name, scales[0],
         (flags & MXP_FLAG_INEXACT) != 0, (flags & MXP_FLAG_OVERFLOW) != 0, (flags & MXP_FLAG_UNDERFLOW) != 0);
  for (i = 0; i < 6; ++i) printf("  %8.4f -> code 0x%02x -> %8.4f\n", x[i], codes[i], y[i]);
  return 0;
}

int main(void) { return run("MXFP4 (E2M1)", mxp_bfmt_ocp_mxfp4_e2m1()) | run("MXINT8", mxp_bfmt_ocp_mxint8()); }
