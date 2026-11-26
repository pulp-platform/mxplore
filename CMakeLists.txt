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

cmake_minimum_required(VERSION 3.16)
project(mxplore VERSION 0.1.0 LANGUAGES C CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(MXPLORE_TOP_LEVEL ON)
else()
  set(MXPLORE_TOP_LEVEL OFF)
endif()

option(MXPLORE_BUILD_TESTS "Build the MXplore tests" ${MXPLORE_TOP_LEVEL})
option(MXPLORE_BUILD_EXAMPLES "Build the MXplore examples" ${MXPLORE_TOP_LEVEL})
option(MXPLORE_WITH_MPFR "Build the MPFR cross-check test when MPFR is found" ON)
option(MXPLORE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(MXPLORE_BUILD_MODELS "Build the validated hardware models" ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(mxplore
  src/format.cpp
  src/block.cpp
  src/dot.cpp)
add_library(mxplore::mxplore ALIAS mxplore)
target_include_directories(mxplore PUBLIC
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(mxplore PRIVATE cxx_std_17)
set_target_properties(mxplore PROPERTIES
  CXX_EXTENSIONS OFF
  POSITION_INDEPENDENT_CODE ON
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR})

function(mxplore_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 $<$<BOOL:${MXPLORE_WARNINGS_AS_ERRORS}>:/WX>)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow
      $<$<BOOL:${MXPLORE_WARNINGS_AS_ERRORS}>:-Werror>)
  endif()
endfunction()
mxplore_warnings(mxplore)

install(TARGETS mxplore EXPORT mxploreTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/mxplore DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT mxploreTargets NAMESPACE mxplore::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mxplore)
configure_package_config_file(cmake/mxploreConfig.cmake.in
  ${PROJECT_BINARY_DIR}/mxploreConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mxplore)
write_basic_package_version_file(${PROJECT_BINARY_DIR}/mxploreConfigVersion.cmake
  COMPATIBILITY SameMinorVersion)
install(FILES
  ${PROJECT_BINARY_DIR}/mxploreConfig.cmake
  ${PROJECT_BINARY_DIR}/mxploreConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/mxplore)

if(MXPLORE_BUILD_MODELS)
  add_subdirectory(models)
endif()

if(MXPLORE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(MXPLORE_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
