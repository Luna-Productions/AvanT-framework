// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string_view>

namespace avant {

inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;
inline constexpr int kVersionPatch = 0;
inline constexpr std::string_view kVersion = "0.1.0";

// External contract identifiers. Bump the major part only for breaking changes.
inline constexpr std::string_view kCapabilitiesSchema = "avant.capabilities/v1";
inline constexpr std::string_view kPlanSchema = "avant.plan/v1";

}  // namespace avant
