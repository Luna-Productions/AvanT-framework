// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/error.hpp"

namespace avant {

std::string_view to_string(ErrorCode code) noexcept {
  switch (code) {
    case ErrorCode::invalid_argument:
      return "invalid_argument";
    case ErrorCode::not_supported:
      return "not_supported";
    case ErrorCode::unavailable:
      return "unavailable";
    case ErrorCode::not_found:
      return "not_found";
    case ErrorCode::resource_exhausted:
      return "resource_exhausted";
    case ErrorCode::io_error:
      return "io_error";
    case ErrorCode::internal:
      return "internal";
  }
  return "internal";
}

std::string format(const Error& error) {
  std::string value(to_string(error.code));
  value.append(": ").append(error.message);
  if (!error.context.empty()) {
    value.append(" (").append(error.context).append(")");
  }
  return value;
}

}  // namespace avant
