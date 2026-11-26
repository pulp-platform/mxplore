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

module tb_questa;
  import "DPI-C" function int tb_init(input longint seed, input longint ops, input longint max_print,
                                      input int directed, input string dump, input longint dump_n);
  import "DPI-C" function int tb_next(output longint a, output longint b, output longint c, output int rm,
                                      output int is_int, output int src_fmt, output int dst_fmt);
  import "DPI-C" function void tb_check(input longint result, input int status);
  import "DPI-C" function int tb_done();
  import "DPI-C" function int tb_report();

  logic        clk = 1'b0, rst_ni = 1'b0, in_valid = 1'b0, out_ready = 1'b1, in_ready, out_valid, is_int;
  logic [63:0] a, b, c, result;
  logic [2:0]  rm;
  logic [3:0]  src_fmt, dst_fmt;
  logic [4:0]  status;
  longint      seed = 1, ops = 100000, max_print = 20, dump_n = 0;
  int          directed = 20, stall = 0;
  string       dump = "";
  bit          took = 1'b1;

  tb_top i_top (
    .clk_i       ( clk       ),
    .rst_ni,
    .a_i         ( a         ),
    .b_i         ( b         ),
    .c_i         ( c         ),
    .rm_i        ( rm        ),
    .int_i       ( is_int    ),
    .src_fmt_i   ( src_fmt   ),
    .dst_fmt_i   ( dst_fmt   ),
    .in_valid_i  ( in_valid  ),
    .in_ready_o  ( in_ready  ),
    .out_ready_i ( out_ready ),
    .result_o    ( result    ),
    .status_o    ( status    ),
    .out_valid_o ( out_valid )
  );

  always #5 clk = ~clk;

  initial begin
    void'($value$plusargs("seed=%d", seed));
    void'($value$plusargs("ops=%d", ops));
    void'($value$plusargs("print=%d", max_print));
    void'($value$plusargs("directed=%d", directed));
    void'($value$plusargs("stall=%d", stall));
    void'($value$plusargs("dump=%s", dump));
    void'($value$plusargs("dumpn=%d", dump_n));
    void'(tb_init(seed, ops, max_print, directed, dump, dump_n));
    void'($urandom(seed));
    repeat (4) @(posedge clk);
    rst_ni = 1'b1;
  end

  always @(posedge clk) begin
    if (rst_ni) begin
      if (out_valid && out_ready) tb_check(result, status);
      took = !in_valid || in_ready;
    end
  end

  always @(negedge clk) begin
    longint la, lb, lc;
    int     irm, iint, isrc, idst;
    if (rst_ni) begin
      if (tb_done()) begin
        void'(tb_report());
        $finish;
      end
      out_ready <= $urandom_range(99) >= stall;
      if (took) begin
        in_valid <= tb_next(la, lb, lc, irm, iint, isrc, idst);
        a        <= la;
        b        <= lb;
        c        <= lc;
        rm       <= irm;
        is_int   <= iint;
        src_fmt  <= isrc;
        dst_fmt  <= idst;
      end
    end
  end
endmodule
