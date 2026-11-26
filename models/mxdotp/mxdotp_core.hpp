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
