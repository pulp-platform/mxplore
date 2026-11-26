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

foreach(example quantize dot_tiers custom_formats)
  add_executable(${example} ${example}.c)
  target_link_libraries(${example} PRIVATE mxplore::mxplore)
  set_target_properties(${example} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  mxplore_warnings(${example})
endforeach()

add_executable(accelerator_tile accelerator_tile.cpp)
target_link_libraries(accelerator_tile PRIVATE mxplore::mxplore)
target_compile_features(accelerator_tile PRIVATE cxx_std_17)
mxplore_warnings(accelerator_tile)

if(MXPLORE_BUILD_TESTS)
  foreach(example quantize dot_tiers custom_formats accelerator_tile)
    add_test(NAME example_${example} COMMAND ${example})
  endforeach()
endif()
