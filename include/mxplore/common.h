// Copyright 2026 ETH Zurich and University of Bologna.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXPLORE_COMMON_H
#define MXPLORE_COMMON_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MXPLORE_VERSION_MAJOR 0
#define MXPLORE_VERSION_MINOR 1
#define MXPLORE_VERSION_PATCH 0

typedef enum mxp_status {
  MXP_OK = 0,
  MXP_ERR_NULL = 1,
  MXP_ERR_INVALID = 2,
  MXP_ERR_UNSUPPORTED = 3,
  MXP_ERR_BUFFER = 4
} mxp_status;

enum {
  MXP_FLAG_INEXACT = 1u << 0,
  MXP_FLAG_UNDERFLOW = 1u << 1,
  MXP_FLAG_OVERFLOW = 1u << 2,
  MXP_FLAG_INVALID = 1u << 3
};

typedef enum mxp_round_mode {
  MXP_RND_NEAREST_EVEN = 0,
  MXP_RND_NEAREST_AWAY = 1,
  MXP_RND_TOWARD_ZERO = 2,
  MXP_RND_UP = 3,
  MXP_RND_DOWN = 4,
  MXP_RND_ODD = 5
} mxp_round_mode;

typedef enum mxp_overflow_mode {
  MXP_OVF_SATURATE = 0,
  MXP_OVF_SPECIAL = 1,
  MXP_OVF_WRAP = 2
} mxp_overflow_mode;

typedef enum mxp_zero_sign {
  MXP_ZERO_IEEE = 0,
  MXP_ZERO_POSITIVE = 1
} mxp_zero_sign;

typedef struct mxp_rounding {
  uint8_t mode;
  uint8_t overflow;
  uint8_t flush_subnormals;
  uint8_t zero_sign;
} mxp_rounding;

mxp_rounding mxp_rounding_make(mxp_round_mode mode, mxp_overflow_mode overflow,
                               int flush_subnormals);
mxp_rounding mxp_rounding_ieee(void);
mxp_rounding mxp_rounding_saturate(void);

const char* mxp_status_string(mxp_status status);
const char* mxp_version_string(void);

#ifdef __cplusplus
}
#endif

#endif
