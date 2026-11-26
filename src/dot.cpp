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

#include "mxplore/dot.h"

#include "block.hpp"
#include "exact_sum.hpp"

namespace mxp {
namespace {

class Operand {
 public:
  mxp_status load(const mxp_mx_operand* op, size_t n) {
    if (!op) return MXP_ERR_NULL;
    const mxp_status st = make_block_info(op->fmt, bi_);
    if (st != MXP_OK) return st;
    if (n && (!op->elems || !op->scales)) return MXP_ERR_NULL;
    elems_ = op->elems;
    scales_ = op->scales;
    return MXP_OK;
  }

  const BlockInfo& info() const { return bi_; }

  Value elem(size_t i) const {
    const unsigned w = static_cast<unsigned>(bi_.e.width);
    return decode(bi_.e, get_bits(elems_, i * w, w));
  }

  Value scale_of(size_t i) {
    const size_t blk = i / bi_.k;
    if (blk != cached_) {
      const unsigned w = static_cast<unsigned>(bi_.s.width);
      scale_ = decode(bi_.s, get_bits(scales_, blk * w, w));
      cached_ = blk;
    }
    return scale_;
  }

 private:
  BlockInfo bi_{};
  const uint8_t* elems_ = nullptr;
  const uint8_t* scales_ = nullptr;
  size_t cached_ = ~static_cast<size_t>(0);
  Value scale_{};
};

struct Range {
  int lsb;
  int bound;
};

mxp_status product_range(const Operand& a, const Operand& b, size_t terms, Range& r) {
  const BlockInfo& x = a.info();
  const BlockInfo& y = b.info();
  if (x.e.sig_bits + x.s.sig_bits + y.e.sig_bits + y.s.sig_bits > 64) return MXP_ERR_UNSUPPORTED;
  r.lsb = x.e.lsb_min + x.s.lsb_min + y.e.lsb_min + y.s.lsb_min;
  r.bound = x.e.bound + x.s.bound + y.e.bound + y.s.bound + bitlen(terms);
  return MXP_OK;
}

void add_products(ExactSum& acc, Operand& a, Operand& b, size_t lo, size_t hi) {
  for (size_t i = lo; i < hi; ++i) {
    const Value f[4] = {a.elem(i), b.elem(i), a.scale_of(i), b.scale_of(i)};
    acc.add_product(f, 4);
  }
}

Value read(const Info& f, uint64_t code, bool daz) {
  const Value v = decode(f, code);
  if (daz && v.cls == MXP_CLASS_FINITE && f.is_float && v.exp + bitlen(v.sig) - 1 < f.emin) {
    return make_zero(v.sign);
  }
  return v;
}

}  // namespace
}  // namespace mxp

using mxp::Info;
using mxp::Value;

extern "C" {

mxp_status mxp_dot_exact(const mxp_mx_operand* a, const mxp_mx_operand* b, size_t n, const mxp_format* addend_fmt,
                         uint64_t addend_code, const mxp_format* out_fmt, mxp_rounding rounding, uint64_t* out_code,
                         uint32_t* flags) {
  mxp::Operand x, y;
  mxp_status st = x.load(a, n);
  if (st == MXP_OK) st = y.load(b, n);
  if (st != MXP_OK) return st;
  Info out;
  st = mxp::make_info(out_fmt, &out);
  if (st == MXP_OK) st = mxp::check_rounding(out, rounding);
  if (st != MXP_OK) return st;
  if (!out_code) return MXP_ERR_NULL;
  mxp::Range r;
  st = mxp::product_range(x, y, n, r);
  if (st != MXP_OK) return st;
  Info add{};
  if (addend_fmt) {
    st = mxp::make_info(addend_fmt, &add);
    if (st != MXP_OK) return st;
    if (addend_code & ~add.code_mask) return MXP_ERR_INVALID;
    r.lsb = std::min(r.lsb, add.lsb_min);
    r.bound = std::max(r.bound, add.bound) + 1;
  }
  mxp::ExactSum acc;
  if (!acc.init(r.lsb, r.bound)) return MXP_ERR_UNSUPPORTED;
  mxp::add_products(acc, x, y, 0, n);
  if (addend_fmt) acc.add(mxp::decode(add, addend_code));
  uint32_t fl = 0;
  *out_code = acc.round(out, rounding, fl);
  if (flags) *flags |= fl;
  return MXP_OK;
}

mxp_status mxp_dot_datapath(const mxp_datapath* dp, const mxp_mx_operand* a, const mxp_mx_operand* b, size_t n,
                            uint64_t acc_in, uint64_t* acc_out, uint32_t* flags) {
  if (!dp || !acc_out) return MXP_ERR_NULL;
  if (dp->round_groups > 1 || dp->daz > 1) return MXP_ERR_INVALID;
  Info acc_fmt, grp_fmt{};
  mxp_status st = mxp::make_info(&dp->acc, &acc_fmt);
  if (st == MXP_OK) st = mxp::check_rounding(acc_fmt, dp->acc_rounding);
  if (st == MXP_OK && dp->round_groups) st = mxp::make_info(&dp->group_fmt, &grp_fmt);
  if (st == MXP_OK && dp->round_groups) st = mxp::check_rounding(grp_fmt, dp->group_rounding);
  if (st != MXP_OK) return st;
  if (acc_in & ~acc_fmt.code_mask) return MXP_ERR_INVALID;
  mxp::Operand x, y;
  st = x.load(a, n);
  if (st == MXP_OK) st = y.load(b, n);
  if (st != MXP_OK) return st;
  const size_t group = dp->group ? dp->group : (n ? n : 1);
  mxp::Range prod;
  st = mxp::product_range(x, y, std::min(group, n), prod);
  if (st != MXP_OK) return st;
  mxp::Range r = dp->round_groups ? mxp::Range{grp_fmt.lsb_min, grp_fmt.bound} : prod;
  r.lsb = std::min(r.lsb, acc_fmt.lsb_min);
  r.bound = std::max(r.bound, acc_fmt.bound) + 1;
  mxp::ExactSum sum;
  if (!sum.init(r.lsb, r.bound)) return MXP_ERR_UNSUPPORTED;
  if (dp->round_groups && !sum.init(prod.lsb, prod.bound)) return MXP_ERR_UNSUPPORTED;
  const bool daz = dp->daz != 0;
  uint64_t acc = acc_in;
  uint32_t fl = 0;
  for (size_t lo = 0; lo < n; lo += group) {
    const size_t hi = std::min(n, lo + group);
    if (dp->round_groups) {
      sum.init(prod.lsb, prod.bound);
      mxp::add_products(sum, x, y, lo, hi);
      const uint64_t g = sum.round(grp_fmt, dp->group_rounding, fl);
      sum.init(r.lsb, r.bound);
      sum.add(mxp::read(grp_fmt, g, daz));
    } else {
      sum.init(r.lsb, r.bound);
      mxp::add_products(sum, x, y, lo, hi);
    }
    sum.add(mxp::read(acc_fmt, acc, daz));
    acc = sum.round(acc_fmt, dp->acc_rounding, fl);
  }
  *acc_out = acc;
  if (flags) *flags |= fl;
  return MXP_OK;
}

}  // extern "C"
