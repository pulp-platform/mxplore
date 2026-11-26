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

add_library(mxplore_models mxdotp/mxdotp.cpp manta/manta.cpp mxcore/mxcore.cpp)
add_library(mxplore::models ALIAS mxplore_models)
target_include_directories(mxplore_models PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)
target_link_libraries(mxplore_models PUBLIC mxplore)
target_compile_features(mxplore_models PRIVATE cxx_std_17)
set_target_properties(mxplore_models PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
mxplore_warnings(mxplore_models)
