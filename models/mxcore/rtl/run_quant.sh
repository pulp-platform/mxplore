#!/bin/bash
# Copyright 2026 ETH Zurich and University of Bologna
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# SPDX-License-Identifier: Apache-2.0
# usage: run_quant.sh [seed] [blocks] [max_print]  (env: WORK, QUESTA, DUMP=<file>, DUMPN)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
WORK=${WORK:-$ROOT/build/mxcore-rtl}
Q=${QUESTA-questa-2023.4}
mkdir -p "$WORK"
for repo in MXCore:mxcore:955ba9dbc28f961ddd89e78de86a93fa408da87f cvfpu:cvfpu:e49def09dfe0e2751a3e349b22efd317afd82b83 \
  hwpe-stream:hwpe-stream:24ce836892e244ac00ce607d26a3b3df8650dbff; do
  IFS=: read -r name dir rev <<<"$repo"
  [ -d "$WORK/$dir" ] || git clone -q "https://github.com/pulp-platform/$name.git" "$WORK/$dir"
  [ "$(git -C "$WORK/$dir" rev-parse HEAD)" = "$rev" ] || git -C "$WORK/$dir" checkout -q "$rev"
done
cmake -S "$ROOT" -B "$WORK/mxplore" -DCMAKE_BUILD_TYPE=Release -DMXPLORE_BUILD_TESTS=OFF \
  -DMXPLORE_BUILD_EXAMPLES=OFF >"$WORK/build.log"
cmake --build "$WORK/mxplore" -j 8 >>"$WORK/build.log"
g++ -std=c++14 -O2 -Wall -fPIC -shared -I"$ROOT/include" -I"$ROOT/models" "$HERE/quant.cpp" \
  "$WORK/mxplore/models/libmxplore_models.a" "$WORK/mxplore/libmxplore.a" -o "$WORK/quant_dpi.so" \
  >>"$WORK/build.log" 2>&1 || {
  tail -20 "$WORK/build.log" >&2
  exit 1
}
cd "$WORK"
[ -d qwork ] || $Q vlib qwork >/dev/null
M=$WORK/mxcore/mxcore-rtl/src
H=$WORK/hwpe-stream/rtl
$Q vlog -sv -quiet -work qwork "$WORK/cvfpu/src/fpnew_pkg.sv" "$WORK/cvfpu/src/mxdotp/fpnew_mxdotp_multi_pkg.sv" \
  "$H/hwpe_stream_package.sv" "$H/hwpe_stream_interfaces.sv" "$M/mxcore_package.sv" "$M/hwpe/block_scale.sv" \
  "$M/hwpe/fp32_to_mxfp8_quantizer.sv" "$M/hwpe/fp32_to_mxfp4_quantizer.sv" "$M/hwpe/fp32_to_bf16_quantizer.sv" \
  "$M/hwpe/mxcore_hwpe_result_quantizer.sv" "$M/hwpe/mxcore_hwpe_block_quantizer.sv" "$HERE/tb_quant.sv" \
  >vlog_quant.log 2>&1 || {
  tail -20 vlog_quant.log >&2
  exit 1
}
LOG=quant_${1:-1}.log
$Q vsim -c -quiet -lib qwork tb_quant -sv_lib "$WORK/quant_dpi" +seed="${1:-1}" +blocks="${2:-100000}" \
  +print="${3:-20}" ${DUMP:+"+dump=$DUMP" "+dumpn=${DUMPN:-1000}"} -do "run -all; quit -f" >"$LOG" 2>&1 || true
sed -n 's/^# //p' "$LOG" | /usr/bin/grep -E '^(EXACT|MODEL|quant|\*\* (Error|Fatal|Warning))' || true
! /usr/bin/grep -qE "ASSERTION FAILURE|\*\* (Error|Fatal)" "$LOG"
/usr/bin/grep -q " 0 model mismatches" "$LOG"
