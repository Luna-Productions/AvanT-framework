// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/backends/dynamic_library.hpp"

#include <utility>

#if defined(__unix__) || defined(__APPLE__)
#include <dlfcn.h>
#endif

namespace avant {

DynamicLibrary::DynamicLibrary(void* handle, std::string name)
    : handle_(handle), name_(std::move(name)) {}

Result<DynamicLibrary> DynamicLibrary::open(std::string_view soname) {
#if defined(__unix__) || defined(__APPLE__)
  ::dlerror();  // clear stale error state
  void* handle = ::dlopen(std::string(soname).c_str(), RTLD_NOW | RTLD_LOCAL);
  if (handle == nullptr) {
    const char* reason = ::dlerror();
    return fail(ErrorCode::unavailable,
                reason != nullptr ? std::string(reason) : std::string("dlopen failed"),
                std::string(soname));
  }
  return DynamicLibrary(handle, std::string(soname));
#else
  return fail(ErrorCode::not_supported,
              "dynamic library loading is implemented for POSIX platforms only",
              std::string(soname));
#endif
}

DynamicLibrary::DynamicLibrary(DynamicLibrary&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)), name_(std::move(other.name_)) {}

DynamicLibrary& DynamicLibrary::operator=(DynamicLibrary&& other) noexcept {
  if (this != &other) {
    if (handle_ != nullptr) {
#if defined(__unix__) || defined(__APPLE__)
      ::dlclose(handle_);
#endif
    }
    handle_ = std::exchange(other.handle_, nullptr);
    name_ = std::move(other.name_);
  }
  return *this;
}

DynamicLibrary::~DynamicLibrary() {
  if (handle_ != nullptr) {
#if defined(__unix__) || defined(__APPLE__)
    ::dlclose(handle_);
#endif
    handle_ = nullptr;
  }
}

void* DynamicLibrary::symbol(std::string_view name) const noexcept {
#if defined(__unix__) || defined(__APPLE__)
  if (handle_ == nullptr) {
    return nullptr;
  }
  return ::dlsym(handle_, std::string(name).c_str());
#else
  (void)name;
  return nullptr;
#endif
}

}  // namespace avant
