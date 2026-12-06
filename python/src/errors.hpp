// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <stdexcept>
#include <string>
#include <utility>

#include <pybind11/pybind11.h>

#include "avant/core/result.hpp"
#include "avant/core/status.hpp"

namespace avant::python {

class AvantError : public std::runtime_error {
 public:
  explicit AvantError(const std::string& message) : std::runtime_error(message) {}
};

class InvalidArgumentError : public AvantError {
 public:
  explicit InvalidArgumentError(const std::string& message)
      : AvantError(message) {}
};

class UnsupportedError : public AvantError {
 public:
  explicit UnsupportedError(const std::string& message) : AvantError(message) {}
};

class NotFoundError : public AvantError {
 public:
  explicit NotFoundError(const std::string& message) : AvantError(message) {}
};

class ResourceExhaustedError : public AvantError {
 public:
  explicit ResourceExhaustedError(const std::string& message)
      : AvantError(message) {}
};

class UnavailableError : public AvantError {
 public:
  explicit UnavailableError(const std::string& message) : AvantError(message) {}
};

class InternalError : public AvantError {
 public:
  explicit InternalError(const std::string& message) : AvantError(message) {}
};

[[noreturn]] inline void throw_status(const Status& status) {
  const std::string message = status.to_string();
  switch (status.code()) {
    case StatusCode::invalid_argument:
      throw InvalidArgumentError(message);
    case StatusCode::unsupported:
      throw UnsupportedError(message);
    case StatusCode::not_found:
      throw NotFoundError(message);
    case StatusCode::resource_exhausted:
      throw ResourceExhaustedError(message);
    case StatusCode::unavailable:
      throw UnavailableError(message);
    case StatusCode::internal:
      throw InternalError(message);
    case StatusCode::ok:
      break;
  }
  throw InternalError(message);
}

inline void check(const Status& status) {
  if (!status.ok()) {
    throw_status(status);
  }
}

template <typename T>
T take(Result<T> result) {
  if (!result.ok()) {
    throw_status(result.status());
  }
  return std::move(result.value());
}

inline void register_exceptions(pybind11::module_& module) {
  auto base = pybind11::register_exception<AvantError>(
      module, "AvantError", PyExc_Exception);
  pybind11::register_exception<InvalidArgumentError>(
      module, "InvalidArgumentError", base.ptr());
  pybind11::register_exception<UnsupportedError>(
      module, "UnsupportedError", base.ptr());
  pybind11::register_exception<NotFoundError>(
      module, "NotFoundError", base.ptr());
  pybind11::register_exception<ResourceExhaustedError>(
      module, "ResourceExhaustedError", base.ptr());
  pybind11::register_exception<UnavailableError>(
      module, "UnavailableError", base.ptr());
  pybind11::register_exception<InternalError>(
      module, "InternalError", base.ptr());
}

}  // namespace avant::python
