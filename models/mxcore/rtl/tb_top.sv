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
  input  logic         clk_i,
  input  logic         rst_ni,
  input  logic [255:0] a_i,
  input  logic [255:0] b_i,
  input  logic [7:0]   sa_i,
  input  logic [7:0]   sb_i,
  input  logic [31:0]  acc_i,
  input  logic [2:0]   rm_i,
  input  logic [3:0]   src_fmt_i,
  input  logic         in_valid_i,
  output logic         in_ready_o,
  input  logic         out_ready_i,
  output logic [31:0]  result_o,
  output logic         out_valid_o
);
  fpnew_mxdotp_multi_opt i_dut (
    .clk_i,
    .rst_ni,
    .operands_a_i ( a_i                                 ),
    .operands_b_i ( b_i                                 ),
    .operands_c_i ( {sb_i, sa_i}                        ),
    .operand_d_i  ( acc_i                               ),
    .rnd_mode_i   ( fpnew_pkg::roundmode_e'(rm_i)       ),
    .src_fmt_i    ( fpnew_pkg::fp_format_e'(src_fmt_i) ),
    .in_valid_i,
    .in_ready_o,
    .flush_i      ( 1'b0                                ),
    .result_o,
    .out_valid_o,
    .out_ready_i,
    .busy_o       (                                     )
  );
endmodule
