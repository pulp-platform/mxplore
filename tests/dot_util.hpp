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

#ifndef MXPLORE_TESTS_DOT_UTIL_HPP
#define MXPLORE_TESTS_DOT_UTIL_HPP

#include <random>
#include <vector>

#include "mxplore/mxplore.h"

namespace mxt {

struct MxVec {
  mxp_block_format bf;
  std::vector<uint32_t> ecodes;
  std::vector<uint32_t> scodes;
  std::vector<uint8_t> elems;
  std::vector<uint8_t> scales;

  void pack() {
    elems.assign(mxp_elem_bytes(&bf, ecodes.size()) + 1, 0);
    scales.assign(mxp_scale_bytes(&bf, ecodes.size()) + 1, 0);
    mxp_pack(mxp_format_width(&bf.elem), ecodes.data(), ecodes.size(), elems.data(), elems.size());
    mxp_pack(mxp_format_width(&bf.scale), scodes.data(), scodes.size(), scales.data(), scales.size());
  }
  mxp_mx_operand op() const { return mxp_mx_operand{&bf, elems.data(), scales.data()}; }
  double elem(size_t i) const {
    double v = 0;
    mxp_to_double(&bf.elem, ecodes[i], &v);
    return v;
  }
  double scale(size_t i) const {
    double v = 0;
    mxp_to_double(&bf.scale, scodes[i / bf.block_size], &v);
    return v;
  }
  double value(size_t i) const { return elem(i) * scale(i); }
};

inline uint32_t random_finite_code(const mxp_format& f, std::mt19937& rng) {
  const unsigned w = mxp_format_width(&f);
  for (;;) {
    const uint32_t c = rng() & ((1u << w) - 1);
    mxp_unpacked u;
    mxp_decode(&f, c, &u);
    if (u.cls <= MXP_CLASS_FINITE) return c;
  }
}

inline MxVec random_vec(const mxp_block_format& bf, size_t n, std::mt19937& rng, int scale_lo, int scale_hi) {
  MxVec v;
  v.bf = bf;
  v.ecodes.resize(n);
  v.scodes.resize(mxp_block_count(&bf, n));
  for (auto& c : v.ecodes) c = random_finite_code(bf.elem, rng);
  for (auto& s : v.scodes)
    s = static_cast<uint32_t>(127 + scale_lo + static_cast<int>(rng() % (scale_hi - scale_lo + 1)));
  v.pack();
  return v;
}

}  // namespace mxt

#endif
