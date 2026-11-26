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

function(mxplore_add_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE mxplore::mxplore)
  target_compile_features(${name} PRIVATE cxx_std_17)
  target_compile_definitions(${name} PRIVATE MXP_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
  mxplore_warnings(${name})
  add_test(NAME ${name} COMMAND ${name})
endfunction()

mxplore_add_test(test_format)
target_compile_definitions(test_format PRIVATE MXP_PROJECT_VERSION="${PROJECT_VERSION}")
mxplore_add_test(test_round_exhaustive)
mxplore_add_test(test_host_fp)
mxplore_add_test(test_block)
mxplore_add_test(test_dot)
mxplore_add_test(test_golden)
if(MXPLORE_BUILD_MODELS)
  mxplore_add_test(test_mxdotp)
  target_link_libraries(test_mxdotp PRIVATE mxplore::models)
  mxplore_add_test(test_manta)
  target_link_libraries(test_manta PRIVATE mxplore::models)
  mxplore_add_test(test_mxcore)
  target_link_libraries(test_mxcore PRIVATE mxplore::models)
endif()

if(NOT MSVC)
  target_compile_options(test_host_fp PRIVATE -frounding-math)
  target_compile_options(test_dot PRIVATE -frounding-math)
endif()

include(CheckCXXSourceCompiles)
check_cxx_source_compiles("
  volatile double d = 1.0;
  int main() { _Float16 h = static_cast<_Float16>(d); return static_cast<double>(h) == 1.0 ? 0 : 1; }"
  MXPLORE_HAVE_FLOAT16)
if(MXPLORE_HAVE_FLOAT16)
  target_compile_definitions(test_host_fp PRIVATE MXP_HAVE_FLOAT16=1)
endif()

if(MXPLORE_WITH_MPFR)
  find_path(MPFR_INCLUDE_DIR mpfr.h)
  find_library(MPFR_LIBRARY mpfr)
  find_library(GMP_LIBRARY gmp)
  if(MPFR_INCLUDE_DIR AND MPFR_LIBRARY AND GMP_LIBRARY)
    mxplore_add_test(test_mpfr)
    target_include_directories(test_mpfr PRIVATE ${MPFR_INCLUDE_DIR})
    target_link_libraries(test_mpfr PRIVATE ${MPFR_LIBRARY} ${GMP_LIBRARY})
  else()
    message(STATUS "MXplore: MPFR not found, skipping test_mpfr")
  endif()
endif()
