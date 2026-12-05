// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
//
// Minimal test harness. A dependency-free harness keeps the foundation
// buildable offline; the runner supports per-case CTest filters so capability
// evidence can name an exact case.
#pragma once

#include <sstream>
#include <string>
#include <vector>

namespace avant_test {

struct Case {
  std::string name;
  void (*fn)();
};

struct Failure {
  std::string message;
};

struct Registrar {
  Registrar(const char* name, void (*fn)());
};

std::vector<Case>& registry();

[[noreturn]] void fail(const std::string& message, const char* file, int line);

int run_all(const std::string& filter);

}  // namespace avant_test

#define AVANT_TEST_CONCAT_INNER(left, right) left##right
#define AVANT_TEST_CONCAT(left, right) AVANT_TEST_CONCAT_INNER(left, right)

// The display name is a string so CTest filters can use dotted names such as
// "capability.ledger_invariants"; the generated symbol comes from __LINE__.
#define AVANT_TEST(display_name)                                                           \
  static void AVANT_TEST_CONCAT(avant_test_case_, __LINE__)();                             \
  static const ::avant_test::Registrar AVANT_TEST_CONCAT(avant_test_registrar_, __LINE__)( \
      display_name, &AVANT_TEST_CONCAT(avant_test_case_, __LINE__));                       \
  static void AVANT_TEST_CONCAT(avant_test_case_, __LINE__)()

#define AVANT_CHECK(condition)                                             \
  do {                                                                     \
    if (!(condition)) {                                                    \
      ::avant_test::fail("check failed: " #condition, __FILE__, __LINE__); \
    }                                                                      \
  } while (false)

#define AVANT_CHECK_EQ(actual, expected)                                                      \
  do {                                                                                        \
    const auto& avant_test_actual = (actual);                                                 \
    const auto& avant_test_expected = (expected);                                             \
    if (!(avant_test_actual == avant_test_expected)) {                                        \
      std::ostringstream avant_test_stream;                                                   \
      avant_test_stream << "expected " #actual " == " #expected ", got " << avant_test_actual \
                        << " vs " << avant_test_expected;                                     \
      ::avant_test::fail(avant_test_stream.str(), __FILE__, __LINE__);                        \
    }                                                                                         \
  } while (false)
