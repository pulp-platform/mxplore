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
# usage: run.sh [seed] [ops] [max_print]  (env: CVFPU, WORK, QUESTA, DIRECTED=<% edge cases>, STALL=<% out stalls>, DUMP, DUMPN)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
WORK=${WORK:-$ROOT/build/mxdotp-rtl}
REV=35cb37e0c604b46bf6b62c0c91b05a60ed7c9cd3
Q=${QUESTA-questa-2023.4}
mkdir -p "$WORK"
if [ -z "${CVFPU:-}" ]; then
  CVFPU=$WORK/cvfpu
  if [ ! -d "$CVFPU" ]; then
    git clone -q https://github.com/pulp-platform/cvfpu.git "$CVFPU"
    git -C "$CVFPU" checkout -q $REV
    git -C "$CVFPU" submodule update -q --init src/common_cells
  fi
fi
[ "$(git -C "$CVFPU" rev-parse HEAD)" = $REV ] || {
  echo "$CVFPU is not at $REV" >&2
  exit 1
}
CC=$CVFPU/src/common_cells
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
$Q vlog -sv -quiet +incdir+"$CC/include" \
  "$CC/src/cf_math_pkg.sv" "$CVFPU/src/fpnew_pkg.sv" "$CVFPU/src/mxdotp/fpnew_mxdotp_multi_pkg.sv" \
  "$CVFPU/src/fpnew_classifier.sv" "$CVFPU/src/fpnew_rounding.sv" \
  "$CVFPU/src/mxdotp/fpnew_mxdotp_multi_modules.sv" "$CVFPU/src/fpnew_mxdotp_multi.sv" \
  "$CVFPU/src/fpnew_mxdotp_multi_wrapper.sv" "$HERE/tb_top.sv" "$HERE/tb_questa.sv" >vlog.log 2>&1 ||
  {
    tail -20 vlog.log >&2
    exit 1
  }
LOG=sim_${1:-1}.log
$Q vsim -c -quiet tb_questa -sv_lib "$WORK/tb_dpi" +seed="${1:-1}" +ops="${2:-100000}" +print="${3:-20}" \
  +directed="${DIRECTED:-20}" +stall="${STALL:-0}" ${DUMP:+"+dump=$DUMP" "+dumpn=${DUMPN:-10000}"} -do "run -all; quit -f" >"$LOG" 2>&1 || true
sed -n 's/^# //p' "$LOG" | /usr/bin/grep -E '^(RESULT|FLAGS|src |fp|int8|cov |seed )' || true
/usr/bin/grep -q " 0 result mismatches, 0 flag-only mismatches, 0 bad NaN-boxes" "$LOG"
