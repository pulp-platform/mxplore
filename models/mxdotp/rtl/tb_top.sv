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

module tb_top (
  input  logic        clk_i,
  input  logic        rst_ni,
  input  logic [63:0] a_i,
  input  logic [63:0] b_i,
  input  logic [63:0] c_i,
  input  logic [2:0]  rm_i,
  input  logic        int_i,
  input  logic [3:0]  src_fmt_i,
  input  logic [3:0]  dst_fmt_i,
  input  logic        in_valid_i,
  output logic        in_ready_o,
  input  logic        out_ready_i,
  output logic [63:0] result_o,
  output logic [4:0]  status_o,
  output logic        out_valid_o
);
  fpnew_pkg::status_t status;

  fpnew_mxdotp_multi_wrapper #(
    .FpSrcFmtConfig  ( 9'b000101111 ),
    .IntSrcFmtConfig ( 4'b1000      ),
    .FpDstFmtConfig  ( 9'b100010000 )
  ) i_dut (
    .clk_i,
    .rst_ni,
    .operands_i      ( {c_i, b_i, a_i} ),
    .is_boxed_i      ( '1 ),
    .rnd_mode_i      ( fpnew_pkg::roundmode_e'(rm_i) ),
    .op_i            ( int_i ? fpnew_pkg::MXDOTPI : fpnew_pkg::MXDOTPF ),
    .op_mod_i        ( 1'b0 ),
    .src_fmt_i       ( fpnew_pkg::fp_format_e'(src_fmt_i) ),
    .int_fmt_i       ( fpnew_pkg::INT8 ),
    .dst_fmt_i       ( fpnew_pkg::fp_format_e'(dst_fmt_i) ),
    .tag_i           ( 1'b0 ),
    .mask_i          ( 1'b1 ),
    .aux_i           ( 1'b0 ),
    .in_valid_i,
    .in_ready_o,
    .flush_i         ( 1'b0 ),
    .result_o,
    .status_o        ( status ),
    .extension_bit_o (),
    .tag_o           (),
    .mask_o          (),
    .aux_o           (),
    .out_valid_o,
    .out_ready_i,
    .busy_o          ()
  );

  assign status_o = status;
endmodule
