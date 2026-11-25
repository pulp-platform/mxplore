/*
 * SPDX-FileCopyrightText: 2026 ETH Zurich and University of Bologna
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MXPLORE_MODELS_MXDOTP_CORE_HPP
#define MXPLORE_MODELS_MXDOTP_CORE_HPP

#include "mxdotp/mxdotp.h"

namespace mxp_models {

// The MXDOTP datapath for up to 64 element pairs, with the accumulator shortcut above_window bits above the window.
mxp_status mxdotp_compute(mxp_mxdotp_src src, bool bf16, mxp_round_mode mode, const uint32_t* a, const uint32_t* b,
                          size_t n, int above_window, uint8_t scale_a, uint8_t scale_b, uint32_t acc, uint32_t* result,
                          uint32_t* flags);

}  // namespace mxp_models

#endif
