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

module tb_quant;
  import "DPI-C" function int q_init(input longint seed, input longint blocks, input longint max_print,
                                     input string dump, input longint dump_n);
  import "DPI-C" function int q_next(output int fp32[32], output int fmt, output int poison);
  import "DPI-C" function void q_check(input int scale, input int e8[32], input int e4[32], input int b16[32]);
  import "DPI-C" function int q_report();

  logic       clk    = 1'b0;
  logic       poison = 1'b0;
  logic [1:0] fmt    = '0;

  hwpe_stream_intf_stream #(.DATA_WIDTH(1024)) fp32_s  (.clk(clk));
  hwpe_stream_intf_stream #(.DATA_WIDTH(256))  mxfp8_s (.clk(clk));
  hwpe_stream_intf_stream #(.DATA_WIDTH(128))  mxfp4_s (.clk(clk));
  hwpe_stream_intf_stream #(.DATA_WIDTH(8))    scale_s (.clk(clk));
  hwpe_stream_intf_stream #(.DATA_WIDTH(512))  bf16_s  (.clk(clk));

  mxcore_hwpe_block_quantizer #(
    .BlockSize      ( 32   ),
    .ScaleWidth     ( 8    ),
    .InputDataWidth ( 1024 )
  ) i_dut (
    .clk_i               ( clk      ),
    .rst_ni              ( 1'b1     ),
    .block_poison_i      ( poison   ),
    .quantize_mxfp4_i    ( fmt == 2 ),
    .quantize_mxfp8alt_i ( fmt == 1 ),
    .quantize_mxfp8_i    ( fmt == 0 ),
    .quantize_bf16_i     ( 1'b0     ),
    .fp32_result_i       ( fp32_s   ),
    .mxfp8_result_o      ( mxfp8_s  ),
    .mxfp4_result_o      ( mxfp4_s  ),
    .mx_result_scale_o   ( scale_s  ),
    .bf16_result_o       ( bf16_s   )
  );

  always #5 clk = ~clk;

  initial begin
    static longint seed = 1, blocks = 100000, max_print = 20, dump_n = 0;
    static string  dump = "";
    int     f[32], ifmt, ipoison, o8[32], o4[32], o16[32];
    void'($value$plusargs("seed=%d", seed));
    void'($value$plusargs("blocks=%d", blocks));
    void'($value$plusargs("print=%d", max_print));
    void'($value$plusargs("dump=%s", dump));
    void'($value$plusargs("dumpn=%d", dump_n));
    void'(q_init(seed, blocks, max_print, dump, dump_n));
    fp32_s.valid  = 1'b0;
    fp32_s.strb   = '1;
    mxfp8_s.ready = 1'b1;
    mxfp4_s.ready = 1'b1;
    scale_s.ready = 1'b1;
    bf16_s.ready  = 1'b1;
    while (q_next(f, ifmt, ipoison)) begin
      @(negedge clk);
      for (int i = 0; i < 32; i++) fp32_s.data[i*32+:32] = f[i];
      fp32_s.valid = 1'b1;
      fmt          = ifmt;
      poison       = ipoison;
      #1;
      if (fp32_s.ready !== 1'b1 || scale_s.valid !== 1'b1 || (ifmt == 2 ? mxfp4_s.valid : mxfp8_s.valid) !== 1'b1)
        $fatal(1, "output stream not valid");
      for (int i = 0; i < 32; i++) begin
        o8[i]  = mxfp8_s.data[i*8+:8];
        o4[i]  = mxfp4_s.data[i*4+:4];
        o16[i] = bf16_s.data[i*16+:16];
      end
      q_check(scale_s.data, o8, o4, o16);
    end
    @(negedge clk);
    fp32_s.valid = 1'b0;
    @(negedge clk);
    void'(q_report());
    $finish;
  end
endmodule
