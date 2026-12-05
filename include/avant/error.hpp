// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <utility>

namespace avant {

enum class ErrorCode {
  invalid_argument,
  not_supported,
  unavailable,
  not_found,
  resource_exhausted,
  io_error,
  internal,
};

std::string_view to_string(ErrorCode code) noexcept;

struct Error {
  ErrorCode code{ErrorCode::internal};
  std::string message;
  std::string context;
};

template<class T>
using Result = std::expected<T, Error>;

using Status = std::expected<void, Error>;

inline std::unexpected<Error> fail(ErrorCode code, std::string message, std::string context = {}) {
  return std::unexpected(Error{code, std::move(message), std::move(context)});
}

// "invalid_argument: quota exceeds device memory (cuda:0)"
std::string format(const Error& error);

}  // namespace avant
