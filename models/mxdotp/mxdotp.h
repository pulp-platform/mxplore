/*
 * SPDX-FileCopyrightText: 2026 ETH Zurich and University of Bologna
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MXPLORE_MODELS_MXDOTP_H
#define MXPLORE_MODELS_MXDOTP_H

#include "mxplore/mxplore.h"

#ifdef __cplusplus
extern "C" {
#endif

/// MXDOTP source format.
typedef enum mxp_mxdotp_src {
  MXP_MXDOTP_FP8 = 0,
  MXP_MXDOTP_FP8ALT = 1,
  MXP_MXDOTP_FP6 = 2,
  MXP_MXDOTP_FP6ALT = 3,
  MXP_MXDOTP_FP4 = 4,
  MXP_MXDOTP_INT8 = 5
} mxp_mxdotp_src;

/// MXDOTP accumulator and result format.
typedef enum mxp_mxdotp_dst { MXP_MXDOTP_FP32 = 0, MXP_MXDOTP_BF16 = 1 } mxp_mxdotp_dst;

/// Element format of an MXDOTP source format.
mxp_format mxp_mxdotp_elem_format(mxp_mxdotp_src src);

/// One cvfpu MXDOTP operation, acc + 2^(sa+sb-254) * sum(a[i]*b[i]), as the RTL computes it.
mxp_status mxp_mxdotp(mxp_mxdotp_src src, mxp_mxdotp_dst dst, mxp_round_mode mode, const uint32_t* a, const uint32_t* b,
                      size_t n, uint8_t scale_a, uint8_t scale_b, uint32_t acc, uint32_t* result, uint32_t* flags);

#ifdef __cplusplus
}
#endif

#endif
