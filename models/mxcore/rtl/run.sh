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
# usage: run.sh [seed] [ops] [max_print]  (env: WORK, QUESTA, DIRECTED=<% edge cases>, STALL=<% out stalls>, DUMP, DUMPN)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
WORK=${WORK:-$ROOT/build/mxcore-rtl}
CVFPU_REV=e49def09dfe0e2751a3e349b22efd317afd82b83
CC_REV=63b7c50d43e462b59506f69d341ff1e40202866d
Q=${QUESTA-questa-2023.4}
mkdir -p "$WORK"
for repo in cvfpu:$CVFPU_REV common_cells:$CC_REV; do
  name=${repo%%:*} rev=${repo#*:}
  [ -d "$WORK/$name" ] || git clone -q "https://github.com/pulp-platform/$name.git" "$WORK/$name"
  [ "$(git -C "$WORK/$name" rev-parse HEAD)" = "$rev" ] || git -C "$WORK/$name" checkout -q "$rev"
done
cmake -S "$ROOT" -B "$WORK/mxplore" -DCMAKE_BUILD_TYPE=Release -DMXPLORE_BUILD_TESTS=OFF \
  -DMXPLORE_BUILD_EXAMPLES=OFF >"$WORK/build.log"
cmake --build "$WORK/mxplore" -j 8 >>"$WORK/build.log"
g++ -std=c++14 -O2 -Wall -fPIC -shared -I"$ROOT/include" -I"$ROOT/models" "$HERE/tb.cpp" \
  "$WORK/mxplore/models/libmxplore_models.a" "$WORK/mxplore/libmxplore.a" -o "$WORK/tb_dpi.so" \
  >>"$WORK/build.log" 2>&1 || {
  tail -20 "$WORK/build.log" >&2
  exit 1
}
cd "$WORK"
[ -d work ] || $Q vlib work >/dev/null
$Q vlog -sv -quiet +incdir+"$WORK/common_cells/include" "$WORK/common_cells/src/cc_pkg.sv" \
  "$WORK/common_cells/src/cc_lzc.sv" "$WORK/cvfpu/src/fpnew_pkg.sv" "$WORK/cvfpu/src/fpnew_mxdotp_multi_opt.sv" \
  "$HERE/tb_top.sv" "$HERE/tb_questa.sv" >vlog.log 2>&1 || {
  tail -20 vlog.log >&2
  exit 1
}
LOG=sim_${1:-1}.log
$Q vsim -c -quiet tb_questa -sv_lib "$WORK/tb_dpi" +seed="${1:-1}" +ops="${2:-100000}" +print="${3:-20}" \
  +directed="${DIRECTED:-20}" +stall="${STALL:-0}" ${DUMP:+"+dump=$DUMP" "+dumpn=${DUMPN:-10000}"} \
  -do "run -all; quit -f" >"$LOG" 2>&1 || true
sed -n 's/^# //p' "$LOG" | /usr/bin/grep -E '^(RESULT|src |fp|cov |seed )' || true
/usr/bin/grep -q " 0 result mismatches" "$LOG"
