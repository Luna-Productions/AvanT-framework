// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <exception>
#include <iostream>
#include <string>
#include <utility>

namespace avant_test {
namespace {

std::string location(const char* file, int line) {
  return std::string(file) + ":" + std::to_string(line);
}

}  // namespace

std::vector<Case>& registry() {
  static std::vector<Case> cases;
  return cases;
}

Registrar::Registrar(const char* name, void (*fn)()) {
  registry().push_back(Case{name, fn});
}

void fail(const std::string& message, const char* file, int line) {
  throw Failure{location(file, line) + ": " + message};
}

int run_all(const std::string& filter) {
  int executed = 0;
  int failures = 0;

  for (const auto& test : registry()) {
    if (!filter.empty() && test.name != filter) {
      continue;
    }
    ++executed;
    std::cout << "[ RUN      ] " << test.name << std::endl;
    try {
      test.fn();
      std::cout << "[       OK ] " << test.name << std::endl;
    } catch (const Failure& failure) {
      ++failures;
      std::cout << "[  FAILED  ] " << test.name << ": " << failure.message << std::endl;
    } catch (const std::exception& error) {
      ++failures;
      std::cout << "[  FAILED  ] " << test.name << ": unexpected exception: " << error.what()
                << std::endl;
    }
  }

  if (executed == 0) {
    std::cout << "no test matched filter '" << filter << "'" << std::endl;
    return 1;
  }

  std::cout << (failures == 0 ? "[  PASSED  ] " : "[  FAILED  ] ") << (executed - failures) << "/"
            << executed << " tests" << std::endl;
  return failures == 0 ? 0 : 1;
}

}  // namespace avant_test

int main(int argc, char** argv) {
  const std::string filter = argc > 1 ? argv[1] : std::string();
  return avant_test::run_all(filter);
}
