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

// Simulator-style use: operands are read from (simulated) memory as encoded bytes, results written back.

#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "mxplore/mxplore.h"

namespace {

struct TileJob {
  size_t m, n, k;
  size_t a_elems, a_scales, b_elems, b_scales, c_out;
};

class MxGemmModel {
 public:
  MxGemmModel(mxp_block_format fmt, mxp_datapath dp) : fmt_(fmt), dp_(dp) {}

  mxp_status run(std::vector<uint8_t>& mem, const TileJob& job) const {
    const size_t row_bytes = mxp_elem_bytes(&fmt_, job.k);
    const size_t row_scales = mxp_scale_bytes(&fmt_, job.k);
    for (size_t i = 0; i < job.m; ++i) {
      for (size_t j = 0; j < job.n; ++j) {
        const mxp_mx_operand a{&fmt_, &mem[job.a_elems + i * row_bytes], &mem[job.a_scales + i * row_scales]};
        const mxp_mx_operand b{&fmt_, &mem[job.b_elems + j * row_bytes], &mem[job.b_scales + j * row_scales]};
        uint64_t acc = 0;
        const mxp_status st = mxp_dot_datapath(&dp_, &a, &b, job.k, 0, &acc, nullptr);
        if (st != MXP_OK) return st;
        const uint32_t bits = static_cast<uint32_t>(acc);
        std::memcpy(&mem[job.c_out + 4 * (i * job.n + j)], &bits, 4);
      }
    }
    return MXP_OK;
  }

 private:
  mxp_block_format fmt_;
  mxp_datapath dp_;
};

}  // namespace

int main() {
  const mxp_block_format fmt = mxp_bfmt_ocp_mxfp4_e2m1();
  const mxp_quant_cfg cfg = mxp_quant_cfg_ocp();
  const TileJob job{4, 3, 64, 0, 512, 1024, 1536, 2048};
  std::vector<uint8_t> mem(4096, 0);
  std::mt19937 rng(1);
  std::normal_distribution<float> dist(0.0f, 1.0f);
  const size_t row_bytes = mxp_elem_bytes(&fmt, job.k), row_scales = mxp_scale_bytes(&fmt, job.k);
  for (size_t r = 0; r < job.m + job.n; ++r) {
    std::vector<float> x(job.k);
    for (auto& v : x) v = dist(rng);
    const bool is_a = r < job.m;
    const size_t idx = is_a ? r : r - job.m;
    uint8_t* e = &mem[(is_a ? job.a_elems : job.b_elems) + idx * row_bytes];
    uint8_t* s = &mem[(is_a ? job.a_scales : job.b_scales) + idx * row_scales];
    if (mxp_quantize_f32(&fmt, &cfg, x.data(), job.k, e, row_bytes, s, row_scales, nullptr) != MXP_OK) return 1;
  }

  mxp_datapath dp{};
  dp.acc = mxp_fmt_binary32();
  dp.acc_rounding = mxp_rounding_ieee();
  dp.group = fmt.block_size;
  if (MxGemmModel(fmt, dp).run(mem, job) != MXP_OK) return 1;

  for (size_t i = 0; i < job.m; ++i) {
    for (size_t j = 0; j < job.n; ++j) {
      float c;
      std::memcpy(&c, &mem[job.c_out + 4 * (i * job.n + j)], 4);
      std::printf("%10.5f ", static_cast<double>(c));
    }
    std::printf("\n");
  }
  return 0;
}
