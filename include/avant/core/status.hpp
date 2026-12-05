// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string>
#include <string_view>

namespace avant {

enum class StatusCode {
  ok = 0,
  invalid_argument,
  unsupported,
  not_found,
  resource_exhausted,
  unavailable,
  internal,
};

[[nodiscard]] std::string_view status_code_name(StatusCode code) noexcept;

// A small, allocation-owning status type. The public API does not throw;
// failures are returned explicitly so callers cannot ignore them silently.
class Status {
 public:
  Status() noexcept = default;
  Status(StatusCode code, std::string message);

  [[nodiscard]] static Status Ok() noexcept { return {}; }

  [[nodiscard]] bool ok() const noexcept { return code_ == StatusCode::ok; }
  [[nodiscard]] StatusCode code() const noexcept { return code_; }
  [[nodiscard]] const std::string& message() const noexcept { return message_; }
  [[nodiscard]] std::string to_string() const;

 private:
  StatusCode code_ = StatusCode::ok;
  std::string message_;
};

}  // namespace avant
