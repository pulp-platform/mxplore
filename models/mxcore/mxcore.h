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

#ifndef MXPLORE_MODELS_MXCORE_H
#define MXPLORE_MODELS_MXCORE_H

#include "mxplore/mxplore.h"

#ifdef __cplusplus
extern "C" {
#endif

/// MXCore MXDOTP source format.
typedef enum mxp_mxcore_src { MXP_MXCORE_FP8 = 0, MXP_MXCORE_FP8ALT = 1, MXP_MXCORE_FP4 = 2 } mxp_mxcore_src;

/// One MXCore MXDOTP operation: 32 FP8 or 64 FP4 element pairs and two E8M0 scales on an FP32 accumulator.
mxp_status mxp_mxcore_dotp(mxp_mxcore_src src, mxp_round_mode mode, const uint32_t* a, const uint32_t* b,
                           uint8_t scale_a, uint8_t scale_b, uint32_t acc, uint32_t* result);

/// MXCore output element format.
typedef enum mxp_mxcore_out {
  MXP_MXCORE_OUT_E5M2 = 0,
  MXP_MXCORE_OUT_E4M3 = 1,
  MXP_MXCORE_OUT_E2M1 = 2
} mxp_mxcore_out;

/// One output block: 32 FP32 results to element codes and an E8M0 scale, as the result quantizer computes them.
mxp_status mxp_mxcore_quantize(mxp_mxcore_out fmt, int poison, const uint32_t* fp32, uint8_t* elems, uint8_t* scale);

/// MXCore's BF16 output stage for one FP32 result.
uint16_t mxp_mxcore_to_bf16(uint32_t fp32);

#ifdef __cplusplus
}
#endif

#endif
