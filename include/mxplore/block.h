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

#ifndef MXPLORE_BLOCK_H
#define MXPLORE_BLOCK_H

#include "mxplore/format.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Block format: element i has the value decode(scale[i / block_size]) * decode(elem[i]).
typedef struct mxp_block_format {
  mxp_format elem;
  mxp_format scale;
  uint32_t block_size;
} mxp_block_format;

/// Checks both formats and the block size.
mxp_status mxp_block_format_check(const mxp_block_format* bf);

/// OCP MXFP8 with E5M2 elements, E8M0 scales, k = 32.
mxp_block_format mxp_bfmt_ocp_mxfp8_e5m2(void);
/// OCP MXFP8 with E4M3 elements, E8M0 scales, k = 32.
mxp_block_format mxp_bfmt_ocp_mxfp8_e4m3(void);
/// OCP MXFP6 with E3M2 elements, E8M0 scales, k = 32.
mxp_block_format mxp_bfmt_ocp_mxfp6_e3m2(void);
/// OCP MXFP6 with E2M3 elements, E8M0 scales, k = 32.
mxp_block_format mxp_bfmt_ocp_mxfp6_e2m3(void);
/// OCP MXFP4 with E2M1 elements, E8M0 scales, k = 32.
mxp_block_format mxp_bfmt_ocp_mxfp4_e2m1(void);
/// OCP MXINT8 with INT8 elements, E8M0 scales, k = 32.
mxp_block_format mxp_bfmt_ocp_mxint8(void);

/// Number of scale blocks for n elements.
size_t mxp_block_count(const mxp_block_format* bf, size_t n);
/// Bytes needed to pack count codes of width bits.
size_t mxp_packed_bytes(unsigned width, size_t count);
/// Bytes needed for n packed elements.
size_t mxp_elem_bytes(const mxp_block_format* bf, size_t n);
/// Bytes needed for the packed scales of n elements.
size_t mxp_scale_bytes(const mxp_block_format* bf, size_t n);

/// Packs codes into a little-endian bit stream: code i occupies bits [i*width, (i+1)*width).
mxp_status mxp_pack(unsigned width, const uint32_t* codes, size_t count, uint8_t* out, size_t out_size);
/// Unpacks count codes of width bits from a stream written by mxp_pack.
mxp_status mxp_unpack(unsigned width, const uint8_t* in, size_t count, uint32_t* codes);

/// How a block scale is chosen from the largest finite magnitude; see docs/concepts.md.
typedef enum mxp_scale_rule {
  MXP_SCALE_OCP = 0,
  MXP_SCALE_OCP_EXPADJ = 1,
  MXP_SCALE_NO_CLIP = 2,
  MXP_SCALE_NEAREST = 3
} mxp_scale_rule;

/// Handling of Inf and NaN inputs in a block.
typedef enum mxp_nonfinite_rule { MXP_NONFINITE_NAN_SCALE = 0, MXP_NONFINITE_ELEMENTWISE = 1 } mxp_nonfinite_rule;

/// Quantization settings: scale rule, scale overflow, non-finite rule and element rounding.
typedef struct mxp_quant_cfg {
  uint8_t scale_rule;
  uint8_t scale_overflow;
  uint8_t nonfinite;
  mxp_rounding elem;
} mxp_quant_cfg;

/// OCP defaults: floor scale rule, NaN scale for Inf or NaN, elements nearest-even with saturation.
mxp_quant_cfg mxp_quant_cfg_ocp(void);

/// Scale code for a block whose largest finite magnitude is amax.
mxp_status mxp_select_scale(const mxp_block_format* bf, const mxp_quant_cfg* cfg, double amax, uint64_t* scale_code,
                            uint32_t* flags);

/// Quantizes n binary32 values into packed elements and scales.
mxp_status mxp_quantize_f32(const mxp_block_format* bf, const mxp_quant_cfg* cfg, const float* x, size_t n,
                            uint8_t* elems, size_t elems_size, uint8_t* scales, size_t scales_size, uint32_t* flags);
/// Quantizes n binary64 values into packed elements and scales.
mxp_status mxp_quantize_f64(const mxp_block_format* bf, const mxp_quant_cfg* cfg, const double* x, size_t n,
                            uint8_t* elems, size_t elems_size, uint8_t* scales, size_t scales_size, uint32_t* flags);

/// Decodes n packed elements and their scales to binary32.
mxp_status mxp_dequantize_f32(const mxp_block_format* bf, const uint8_t* elems, const uint8_t* scales, size_t n,
                              float* out, uint32_t* flags);
/// Decodes n packed elements and their scales to binary64.
mxp_status mxp_dequantize_f64(const mxp_block_format* bf, const uint8_t* elems, const uint8_t* scales, size_t n,
                              double* out, uint32_t* flags);

#ifdef __cplusplus
}
#endif

#endif
