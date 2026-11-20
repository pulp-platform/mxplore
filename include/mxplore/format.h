// Copyright 2026 ETH Zurich and University of Bologna.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXPLORE_FORMAT_H
#define MXPLORE_FORMAT_H

#include "mxplore/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum mxp_kind { MXP_KIND_FLOAT = 0, MXP_KIND_INT = 1 } mxp_kind;

typedef enum mxp_specials {
  MXP_SPECIALS_NONE = 0,
  MXP_SPECIALS_IEEE = 1,
  MXP_SPECIALS_FN = 2,
  MXP_SPECIALS_FNUZ = 3
} mxp_specials;

typedef enum mxp_int_encoding {
  MXP_INT_TWOS_COMPLEMENT = 0,
  MXP_INT_SIGN_MAGNITUDE = 1
} mxp_int_encoding;

// Encoding semantics of every field are specified in docs/formats.md.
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

typedef enum mxp_class {
  MXP_CLASS_ZERO = 0,
  MXP_CLASS_FINITE = 1,
  MXP_CLASS_INF = 2,
  MXP_CLASS_NAN = 3
} mxp_class;

// Exact value (-1)^sign * sig * 2^exp; sig is non-zero iff cls == MXP_CLASS_FINITE.
typedef struct mxp_unpacked {
  uint8_t cls;
  uint8_t sign;
  int32_t exp;
  uint64_t sig;
} mxp_unpacked;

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

mxp_format mxp_format_float(unsigned exp_bits, unsigned man_bits, int bias,
                            mxp_specials specials, int subnormals, int has_sign);
mxp_format mxp_format_int(unsigned width, int lsb_exp, int has_sign,
                          mxp_int_encoding encoding, int symmetric);

mxp_status mxp_format_check(const mxp_format* f);
mxp_status mxp_format_get_props(const mxp_format* f, mxp_format_props* out);
unsigned mxp_format_width(const mxp_format* f);

mxp_format mxp_fmt_binary64(void);
mxp_format mxp_fmt_binary32(void);
mxp_format mxp_fmt_binary16(void);
mxp_format mxp_fmt_bfloat16(void);
mxp_format mxp_fmt_ocp_e5m2(void);
mxp_format mxp_fmt_ocp_e4m3(void);
mxp_format mxp_fmt_ocp_e3m2(void);
mxp_format mxp_fmt_ocp_e2m3(void);
mxp_format mxp_fmt_ocp_e2m1(void);
mxp_format mxp_fmt_ocp_e8m0(void);
mxp_format mxp_fmt_ocp_int8(void);
mxp_format mxp_fmt_e4m3fnuz(void);
mxp_format mxp_fmt_e5m2fnuz(void);

mxp_status mxp_decode(const mxp_format* f, uint64_t code, mxp_unpacked* out);
mxp_status mxp_encode(const mxp_format* f, mxp_unpacked value, mxp_rounding rounding,
                      uint64_t* code, uint32_t* flags);
mxp_status mxp_to_double(const mxp_format* f, uint64_t code, double* out);
mxp_status mxp_from_double(const mxp_format* f, double x, mxp_rounding rounding,
                           uint64_t* code, uint32_t* flags);
mxp_status mxp_convert(const mxp_format* from, uint64_t code, const mxp_format* to,
                       mxp_rounding rounding, uint64_t* out, uint32_t* flags);

#ifdef __cplusplus
}
#endif

#endif
