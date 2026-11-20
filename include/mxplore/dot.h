// Copyright 2026 ETH Zurich and University of Bologna.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXPLORE_DOT_H
#define MXPLORE_DOT_H

#include "mxplore/block.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mxp_mx_operand {
  const mxp_block_format* fmt;
  const uint8_t* elems;
  const uint8_t* scales;
} mxp_mx_operand;

// Mathematical reference: exact sum of all products and the addend, rounded once.
mxp_status mxp_dot_exact(const mxp_mx_operand* a, const mxp_mx_operand* b, size_t n,
                         const mxp_format* addend_fmt, uint64_t addend_code,
                         const mxp_format* out_fmt, mxp_rounding rounding,
                         uint64_t* out_code, uint32_t* flags);

// Zero-initialize, then set fields: zero values select the exact behaviour.
typedef struct mxp_datapath {
  mxp_format acc;
  mxp_rounding acc_rounding;
  uint32_t group;
  uint8_t round_groups;
  uint8_t daz;
  mxp_format group_fmt;
  mxp_rounding group_rounding;
} mxp_datapath;

// Per group: acc = round(acc + g), g = exact group sum, rounded into group_fmt if round_groups.
mxp_status mxp_dot_datapath(const mxp_datapath* dp, const mxp_mx_operand* a,
                            const mxp_mx_operand* b, size_t n, uint64_t acc_in,
                            uint64_t* acc_out, uint32_t* flags);

#ifdef __cplusplus
}
#endif

#endif
