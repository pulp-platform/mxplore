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

#ifndef MXPLORE_FORMAT_H
#define MXPLORE_FORMAT_H

#include "mxplore/common.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Floating-point or integer format.
typedef enum mxp_kind { MXP_KIND_FLOAT = 0, MXP_KIND_INT = 1 } mxp_kind;

/// Special values: NONE (all finite), IEEE (Inf and NaN), FN (all-ones NaN), FNUZ (NaN in place of -0).
typedef enum mxp_specials {
  MXP_SPECIALS_NONE = 0,
  MXP_SPECIALS_IEEE = 1,
  MXP_SPECIALS_FN = 2,
  MXP_SPECIALS_FNUZ = 3
} mxp_specials;

/// Encoding of a signed integer format.
typedef enum mxp_int_encoding { MXP_INT_TWOS_COMPLEMENT = 0, MXP_INT_SIGN_MAGNITUDE = 1 } mxp_int_encoding;

/// Element or scale format: what each code means. The fields are explained in docs/concepts.md.
typedef struct mxp_format {
  uint8_t kind;
  uint8_t has_sign;
  uint8_t exp_bits;
  uint8_t man_bits;
  uint8_t specials;
  uint8_t subnormals;
  uint8_t int_encoding;
  uint8_t int_symmetric;
  int32_t bias;
  int32_t int_lsb_exp;
} mxp_format;

/// Class of a decoded value.
typedef enum mxp_class { MXP_CLASS_ZERO = 0, MXP_CLASS_FINITE = 1, MXP_CLASS_INF = 2, MXP_CLASS_NAN = 3 } mxp_class;

/// Exact value (-1)^sign * sig * 2^exp; sig is non-zero iff cls is MXP_CLASS_FINITE.
typedef struct mxp_unpacked {
  uint8_t cls;
  uint8_t sign;
  int32_t exp;
  uint64_t sig;
} mxp_unpacked;

/// Derived properties of a format: width, precision, exponent range, special codes, extremes.
typedef struct mxp_format_props {
  uint32_t width;
  uint32_t precision;
  int32_t emin;
  int32_t emax;
  uint8_t has_zero;
  uint8_t has_neg_zero;
  uint8_t has_inf;
  uint8_t has_nan;
  uint64_t max_code;
  uint64_t min_code;
  uint64_t nan_code;
  double max_value;
  double min_value;
} mxp_format_props;

/// Float format descriptor; validate it with mxp_format_check.
mxp_format mxp_format_float(unsigned exp_bits, unsigned man_bits, int bias, mxp_specials specials, int subnormals,
                            int has_sign);
/// Integer format descriptor with the value integer * 2^lsb_exp; validate it with mxp_format_check.
mxp_format mxp_format_int(unsigned width, int lsb_exp, int has_sign, mxp_int_encoding encoding, int symmetric);

/// MXP_OK if every code is defined, else MXP_ERR_INVALID or MXP_ERR_UNSUPPORTED.
mxp_status mxp_format_check(const mxp_format* f);
/// Computes the derived properties of a format.
mxp_status mxp_format_get_props(const mxp_format* f, mxp_format_props* out);
/// Code width in bits, or 0 for an invalid descriptor.
unsigned mxp_format_width(const mxp_format* f);

/// IEEE 754 binary64.
mxp_format mxp_fmt_binary64(void);
/// IEEE 754 binary32.
mxp_format mxp_fmt_binary32(void);
/// IEEE 754 binary16.
mxp_format mxp_fmt_binary16(void);
/// bfloat16: E8M7, bias 127, IEEE specials.
mxp_format mxp_fmt_bfloat16(void);
/// OCP FP8 E5M2: bias 15, IEEE specials, max 57344.
mxp_format mxp_fmt_ocp_e5m2(void);
/// OCP FP8 E4M3: bias 7, NaN only at S.1111.111, max 448.
mxp_format mxp_fmt_ocp_e4m3(void);
/// OCP FP6 E3M2: bias 3, no specials, max 28.
mxp_format mxp_fmt_ocp_e3m2(void);
/// OCP FP6 E2M3: bias 1, no specials, max 7.5.
mxp_format mxp_fmt_ocp_e2m3(void);
/// OCP FP4 E2M1: bias 1, no specials, max 6.
mxp_format mxp_fmt_ocp_e2m1(void);
/// OCP E8M0 scale: unsigned, bias 127, no zero, NaN at 0xFF.
mxp_format mxp_fmt_ocp_e8m0(void);
/// OCP MXINT8 element: 8-bit two's complement with LSB 2^-6, symmetric.
mxp_format mxp_fmt_ocp_int8(void);
/// E4M3 FNUZ: bias 8, NaN at 0x80, max 240.
mxp_format mxp_fmt_e4m3fnuz(void);
/// E5M2 FNUZ: bias 16, NaN at 0x80, max 57344.
mxp_format mxp_fmt_e5m2fnuz(void);

/// Decodes a code exactly.
mxp_status mxp_decode(const mxp_format* f, uint64_t code, mxp_unpacked* out);
/// Rounds an exact value into a code, once.
mxp_status mxp_encode(const mxp_format* f, mxp_unpacked value, mxp_rounding rounding, uint64_t* code, uint32_t* flags);
/// Decodes a code to a double; every format value is exact in binary64.
mxp_status mxp_to_double(const mxp_format* f, uint64_t code, double* out);
/// Rounds a double into a code, once.
mxp_status mxp_from_double(const mxp_format* f, double x, mxp_rounding rounding, uint64_t* code, uint32_t* flags);
/// Converts a code from one format to another with a single rounding.
mxp_status mxp_convert(const mxp_format* from, uint64_t code, const mxp_format* to, mxp_rounding rounding,
                       uint64_t* out, uint32_t* flags);

#ifdef __cplusplus
}
#endif

#endif
