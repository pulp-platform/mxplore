/*
 * SPDX-FileCopyrightText: 2026 ETH Zurich and University of Bologna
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
