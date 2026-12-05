// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <string>
#include <string_view>

#include "avant/error.hpp"

namespace avant {

// Owns a handle from dlopen(). Probes use it so that AvanT can be built and
// tested on hosts without vendor SDKs, and so a missing driver is a normal
// reported condition rather than a link error.
class DynamicLibrary {
public:
  static Result<DynamicLibrary> open(std::string_view soname);

  DynamicLibrary(const DynamicLibrary&) = delete;
  DynamicLibrary& operator=(const DynamicLibrary&) = delete;
  DynamicLibrary(DynamicLibrary&& other) noexcept;
  DynamicLibrary& operator=(DynamicLibrary&& other) noexcept;
  ~DynamicLibrary();

  void* symbol(std::string_view name) const noexcept;

  const std::string& name() const noexcept { return name_; }

private:
  DynamicLibrary(void* handle, std::string name);

  void* handle_{nullptr};
  std::string name_;
};

// Typed symbol lookup. Returns ErrorCode::not_supported when the symbol is
// absent, which callers report as a degraded probe rather than a crash.
template<class Fn>
Result<Fn> load_symbol(const DynamicLibrary& library, std::string_view name) {
  void* address = library.symbol(name);
  if (address == nullptr) {
    return fail(ErrorCode::not_supported, "symbol not found: " + std::string(name), library.name());
  }
  return reinterpret_cast<Fn>(address);
}

}  // namespace avant
