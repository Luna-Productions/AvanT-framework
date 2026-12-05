// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/core/status.hpp"

#include <utility>

namespace avant {

std::string_view status_code_name(StatusCode code) noexcept {
  switch (code) {
    case StatusCode::ok:
      return "ok";
    case StatusCode::invalid_argument:
      return "invalid_argument";
    case StatusCode::unsupported:
      return "unsupported";
    case StatusCode::not_found:
      return "not_found";
    case StatusCode::resource_exhausted:
      return "resource_exhausted";
    case StatusCode::unavailable:
      return "unavailable";
    case StatusCode::internal:
      return "internal";
  }
  return "unknown";
}

Status::Status(StatusCode code, std::string message)
    : code_(code), message_(std::move(message)) {}

std::string Status::to_string() const {
  if (ok()) {
    return "ok";
  }
  return std::string(status_code_name(code_)) + ": " + message_;
}

}  // namespace avant
