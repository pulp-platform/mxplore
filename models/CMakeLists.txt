# SPDX-FileCopyrightText: 2026 ETH Zurich and University of Bologna
#
# SPDX-License-Identifier: Apache-2.0

add_library(mxplore_models mxdotp/mxdotp.cpp manta/manta.cpp mxcore/mxcore.cpp)
add_library(mxplore::models ALIAS mxplore_models)
target_include_directories(mxplore_models PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)
target_link_libraries(mxplore_models PUBLIC mxplore)
target_compile_features(mxplore_models PRIVATE cxx_std_17)
set_target_properties(mxplore_models PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
mxplore_warnings(mxplore_models)
