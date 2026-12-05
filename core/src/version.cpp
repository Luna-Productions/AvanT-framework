// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/version.hpp"

#include <string>
#include <string_view>

namespace avant {
namespace {

#if defined(__clang__)
constexpr std::string_view kCompiler = "clang " __clang_version__;
#elif defined(__GNUC__)
constexpr std::string_view kCompiler = "gcc " __VERSION__;
#elif defined(_MSC_VER)
constexpr std::string_view kCompiler = "msvc";
#else
constexpr std::string_view kCompiler = "unknown compiler";
#endif

#if defined(AVANT_BUILD_TYPE)
constexpr std::string_view kBuildType = AVANT_BUILD_TYPE;
#else
constexpr std::string_view kBuildType = "unknown";
#endif

#if defined(AVANT_GIT_REVISION)
constexpr std::string_view kRevision = AVANT_GIT_REVISION;
#else
constexpr std::string_view kRevision = "unknown";
#endif

}  // namespace

std::string_view build_info() noexcept {
  // Static storage: the string is assembled once and never invalidated.
  static const std::string info = [] {
    std::string value;
    value.append(kCompiler);
    value.append(", C++").append(std::to_string(__cplusplus));
    value.append(", ").append(kBuildType);
    value.append(", rev ").append(kRevision);
    return value;
  }();
  return info;
}

}  // namespace avant
