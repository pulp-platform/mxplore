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

#ifndef MXPLORE_TESTS_HARNESS_HPP
#define MXPLORE_TESTS_HARNESS_HPP

#include <cstdio>
#include <sstream>
#include <string>
#include <type_traits>

namespace mxt {

inline long& checks() {
  static long n = 0;
  return n;
}

inline long& failures() {
  static long n = 0;
  return n;
}

inline std::string& context() {
  static std::string s;
  return s;
}

template <class T>
std::string show(const T& v) {
  std::ostringstream os;
  if constexpr (std::is_integral<T>::value) {
    os << static_cast<long long>(v) << " (0x" << std::hex << static_cast<unsigned long long>(v) << ")";
  } else if constexpr (std::is_floating_point<T>::value) {
    os << std::hexfloat << v;
  } else {
    os << v;
  }
  return os.str();
}

inline void fail(const char* file, int line, const std::string& msg) {
  if (failures()++ < 40) {
    std::fprintf(stderr, "%s:%d: %s%s%s\n", file, line, msg.c_str(), context().empty() ? "" : "  [",
                 context().empty() ? "" : (context() + "]").c_str());
  }
}

template <class A, class B>
void check_eq(const A& a, const B& b, const char* ea, const char* eb, const char* file, int line) {
  ++checks();
  if (!(a == b)) fail(file, line, std::string(ea) + " == " + eb + ": " + show(a) + " vs " + show(b));
}

inline int report(const char* name) {
  std::printf("%s: %ld checks, %ld failures\n", name, checks(), failures());
  return failures() ? 1 : 0;
}

template <class... Args>
std::string fmt(const char* f, Args... args) {
  char buf[512];
  std::snprintf(buf, sizeof buf, f, args...);
  return buf;
}

}  // namespace mxt

#define MXT_CHECK(cond)                                \
  do {                                                 \
    ++mxt::checks();                                   \
    if (!(cond)) mxt::fail(__FILE__, __LINE__, #cond); \
  } while (0)

#define MXT_EQ(a, b) mxt::check_eq((a), (b), #a, #b, __FILE__, __LINE__)

#endif
