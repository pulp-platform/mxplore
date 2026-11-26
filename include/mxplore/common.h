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

/// Status code returned by every function that can fail.
typedef enum mxp_status {
  MXP_OK = 0,
  MXP_ERR_NULL = 1,
  MXP_ERR_INVALID = 2,
  MXP_ERR_UNSUPPORTED = 3,
  MXP_ERR_BUFFER = 4
} mxp_status;

/// Exception flags, ORed into the caller's flags word.
enum mxp_flag {
  MXP_FLAG_INEXACT = 1u << 0,
  MXP_FLAG_UNDERFLOW = 1u << 1,
  MXP_FLAG_OVERFLOW = 1u << 2,
  MXP_FLAG_INVALID = 1u << 3
};

/// Rounding direction.
typedef enum mxp_round_mode {
  MXP_RND_NEAREST_EVEN = 0,
  MXP_RND_NEAREST_AWAY = 1,
  MXP_RND_TOWARD_ZERO = 2,
  MXP_RND_UP = 3,
  MXP_RND_DOWN = 4,
  MXP_RND_ODD = 5
} mxp_round_mode;

/// Result on overflow: saturate, IEEE behaviour (Inf or NaN), or wrap (integers only).
typedef enum mxp_overflow_mode { MXP_OVF_SATURATE = 0, MXP_OVF_SPECIAL = 1, MXP_OVF_WRAP = 2 } mxp_overflow_mode;

/// Sign of zero results: IEEE rules, or always +0.
typedef enum mxp_zero_sign { MXP_ZERO_IEEE = 0, MXP_ZERO_POSITIVE = 1 } mxp_zero_sign;

/// Rounding policy of one conversion: mode, overflow, flush-to-zero and zero sign.
typedef struct mxp_rounding {
  uint8_t mode;
  uint8_t overflow;
  uint8_t flush_subnormals;
  uint8_t zero_sign;
} mxp_rounding;

/// Builds a rounding policy with IEEE zero signs.
mxp_rounding mxp_rounding_make(mxp_round_mode mode, mxp_overflow_mode overflow, int flush_subnormals);
/// Nearest-even with IEEE overflow (Inf or NaN) and no flush.
mxp_rounding mxp_rounding_ieee(void);
/// Nearest-even with saturation and no flush.
mxp_rounding mxp_rounding_saturate(void);

/// Short text for a status code.
const char* mxp_status_string(mxp_status status);
/// Library version as "major.minor.patch".
const char* mxp_version_string(void);

#ifdef __cplusplus
}
#endif

#endif
