// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/core/time.hpp"

#include <ctime>
#include <string>

namespace avant {
namespace {

std::tm to_utc(std::time_t value) {
  std::tm result{};
#if defined(_WIN32)
  gmtime_s(&result, &value);
#else
  gmtime_r(&value, &result);
#endif
  return result;
}

}  // namespace

std::string utc_now_iso8601() {
  const std::time_t now = std::time(nullptr);
  const std::tm utc = to_utc(now);
  char buffer[32]{};
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utc);
  return std::string(buffer);
}

}  // namespace avant
