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

#ifndef MXPLORE_MODELS_MANTA_H
#define MXPLORE_MODELS_MANTA_H

#include "mxplore/mxplore.h"

#ifdef __cplusplus
extern "C" {
#endif

/// One MANTA output element in FP32: acc_in plus n int8 products in blocks of block_size; see docs/models/manta.md.
mxp_status mxp_manta_dot(const int8_t* a, const int8_t* b, size_t n, uint32_t block_size, const uint8_t* scale_a,
                         const uint8_t* scale_b, uint32_t acc_in, uint32_t* acc_out);

/// MANTA's BF16 output stage for one FP32 result.
uint16_t mxp_manta_to_bf16(uint32_t fp32);

/// One MXINT8 output block: 32 BF16 values to int8 elements of weight 1 and an E8M0 scale byte.
mxp_status mxp_manta_quantize(const uint16_t* bf16, int8_t* elems, uint8_t* scale);

#ifdef __cplusplus
}
#endif

#endif
