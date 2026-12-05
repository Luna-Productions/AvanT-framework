// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <string_view>

namespace avant {

inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;
inline constexpr int kVersionPatch = 0;
inline constexpr std::string_view kVersionString = "0.1.0";

// Release stage of the tree. "foundation" means the public API is not stable.
inline constexpr std::string_view kReleaseStage = "foundation";

// Compiler, language standard and build type captured at build time.
std::string_view build_info() noexcept;

}  // namespace avant
