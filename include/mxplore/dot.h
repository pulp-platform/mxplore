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

#ifndef MXPLORE_DOT_H
#define MXPLORE_DOT_H

#include "mxplore/block.h"

#ifdef __cplusplus
extern "C" {
#endif

/// MX operand: a block format with its packed elements and scales.
typedef struct mxp_mx_operand {
  const mxp_block_format* fmt;
  const uint8_t* elems;
  const uint8_t* scales;
} mxp_mx_operand;

/// Computes the exact sum of all products and an optional addend, then rounds once.
mxp_status mxp_dot_exact(const mxp_mx_operand* a, const mxp_mx_operand* b, size_t n, const mxp_format* addend_fmt,
                         uint64_t addend_code, const mxp_format* out_fmt, mxp_rounding rounding, uint64_t* out_code,
                         uint32_t* flags);

/// Datapath settings for the accumulator, product groups, and optional group rounding.
typedef struct mxp_datapath {
  mxp_format acc;
  mxp_rounding acc_rounding;
  uint32_t group;
  uint8_t round_groups;
  uint8_t daz;
  mxp_format group_fmt;
  mxp_rounding group_rounding;
} mxp_datapath;

/// Sums each product group, optionally rounds it, then adds it to the accumulator with rounding.
mxp_status mxp_dot_datapath(const mxp_datapath* dp, const mxp_mx_operand* a, const mxp_mx_operand* b, size_t n,
                            uint64_t acc_in, uint64_t* acc_out, uint32_t* flags);

#ifdef __cplusplus
}
#endif

#endif
