/*
 * SPDX-FileCopyrightText: 2026 ETH Zurich and University of Bologna
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MXPLORE_SRC_BLOCK_HPP
#define MXPLORE_SRC_BLOCK_HPP

#include "core.hpp"
#include "mxplore/block.h"

namespace mxp {

struct BlockInfo {
  Info e;
  Info s;
  size_t k;
};

inline mxp_status make_block_info(const mxp_block_format* bf, BlockInfo& bi) {
  if (!bf) return MXP_ERR_NULL;
  mxp_status st = make_info(&bf->elem, &bi.e);
  if (st == MXP_OK) st = make_info(&bf->scale, &bi.s);
  if (st != MXP_OK) return st;
  if (bf->block_size == 0) return MXP_ERR_INVALID;
  if (bi.e.width > 32 || bi.s.width > 32 || bi.e.sig_bits > 24 || bi.s.sig_bits > 24) {
    return MXP_ERR_UNSUPPORTED;
  }
  bi.k = bf->block_size;
  return MXP_OK;
}

inline void put_bits(uint8_t* buf, size_t pos, unsigned width, uint64_t v) {
  while (width) {
    const unsigned off = static_cast<unsigned>(pos & 7);
    const unsigned take = std::min(width, 8 - off);
    buf[pos >> 3] |= static_cast<uint8_t>((v & low_mask(static_cast<int>(take))) << off);
    v >>= take;
    pos += take;
    width -= take;
  }
}

inline uint64_t get_bits(const uint8_t* buf, size_t pos, unsigned width) {
  uint64_t v = 0;
  unsigned got = 0;
  while (got < width) {
    const unsigned off = static_cast<unsigned>(pos & 7);
    const unsigned take = std::min(width - got, 8 - off);
    v |= static_cast<uint64_t>((buf[pos >> 3] >> off) & low_mask(static_cast<int>(take))) << got;
    pos += take;
    got += take;
  }
  return v;
}

inline size_t packed_bytes(unsigned width, size_t count) { return (count / 8) * width + ((count % 8) * width + 7) / 8; }

}  // namespace mxp

#endif
