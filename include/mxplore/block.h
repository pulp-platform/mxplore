// Copyright 2026 ETH Zurich and University of Bologna.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXPLORE_BLOCK_H
#define MXPLORE_BLOCK_H

#include "mxplore/format.h"

#ifdef __cplusplus
extern "C" {
#endif

// Value of element i: decode(scale[i / block_size]) * decode(elem[i]).
typedef struct mxp_block_format {
  mxp_format elem;
  mxp_format scale;
  uint32_t block_size;
} mxp_block_format;

mxp_status mxp_block_format_check(const mxp_block_format* bf);

mxp_block_format mxp_bfmt_ocp_mxfp8_e5m2(void);
mxp_block_format mxp_bfmt_ocp_mxfp8_e4m3(void);
mxp_block_format mxp_bfmt_ocp_mxfp6_e3m2(void);
mxp_block_format mxp_bfmt_ocp_mxfp6_e2m3(void);
mxp_block_format mxp_bfmt_ocp_mxfp4_e2m1(void);
mxp_block_format mxp_bfmt_ocp_mxint8(void);

size_t mxp_block_count(const mxp_block_format* bf, size_t n);
size_t mxp_packed_bytes(unsigned width, size_t count);
size_t mxp_elem_bytes(const mxp_block_format* bf, size_t n);
size_t mxp_scale_bytes(const mxp_block_format* bf, size_t n);

// Dense little-endian bit stream: code i occupies stream bits [i*width, (i+1)*width).
mxp_status mxp_pack(unsigned width, const uint32_t* codes, size_t count, uint8_t* out,
                    size_t out_size);
mxp_status mxp_unpack(unsigned width, const uint8_t* in, size_t count, uint32_t* codes);

typedef enum mxp_scale_rule {
  MXP_SCALE_OCP = 0,
  MXP_SCALE_OCP_EXPADJ = 1,
  MXP_SCALE_NO_CLIP = 2,
  MXP_SCALE_NEAREST = 3
} mxp_scale_rule;

typedef enum mxp_nonfinite_rule {
  MXP_NONFINITE_NAN_SCALE = 0,
  MXP_NONFINITE_ELEMENTWISE = 1
} mxp_nonfinite_rule;

typedef struct mxp_quant_cfg {
  uint8_t scale_rule;
  uint8_t scale_overflow;
  uint8_t nonfinite;
  mxp_rounding elem;
} mxp_quant_cfg;

mxp_quant_cfg mxp_quant_cfg_ocp(void);

mxp_status mxp_select_scale(const mxp_block_format* bf, const mxp_quant_cfg* cfg,
                            double amax, uint64_t* scale_code, uint32_t* flags);

mxp_status mxp_quantize_f32(const mxp_block_format* bf, const mxp_quant_cfg* cfg,
                            const float* x, size_t n, uint8_t* elems, size_t elems_size,
                            uint8_t* scales, size_t scales_size, uint32_t* flags);
mxp_status mxp_quantize_f64(const mxp_block_format* bf, const mxp_quant_cfg* cfg,
                            const double* x, size_t n, uint8_t* elems, size_t elems_size,
                            uint8_t* scales, size_t scales_size, uint32_t* flags);

mxp_status mxp_dequantize_f32(const mxp_block_format* bf, const uint8_t* elems,
                              const uint8_t* scales, size_t n, float* out, uint32_t* flags);
mxp_status mxp_dequantize_f64(const mxp_block_format* bf, const uint8_t* elems,
                              const uint8_t* scales, size_t n, double* out, uint32_t* flags);

#ifdef __cplusplus
}
#endif

#endif
