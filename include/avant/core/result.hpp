// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdlib>
#include <optional>
#include <utility>

#include "avant/core/status.hpp"

namespace avant {

// Result<T> holds either a value or a non-ok Status. Accessing value() on a
// failed result is a programming error; the accessor terminates the process.
template <typename T>
class [[nodiscard]] Result {
 public:
  Result(T value) : value_(std::move(value)) {}
  Result(Status status) : status_(std::move(status)) {}

  [[nodiscard]] bool ok() const noexcept { return value_.has_value(); }
  [[nodiscard]] const Status& status() const noexcept { return status_; }

  [[nodiscard]] const T& value() const {
    if (!value_) {
      std::abort();
    }
    return *value_;
  }

  [[nodiscard]] T& value() {
    if (!value_) {
      std::abort();
    }
    return *value_;
  }

 private:
  std::optional<T> value_;
  Status status_;
};

}  // namespace avant
