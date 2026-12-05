// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string>
#include <string_view>

#include "avant/core/result.hpp"
#include "avant/scheduler/planner.hpp"

namespace avant {

// Unknown additive members are accepted so a newer writer does not break an
// older reader.

[[nodiscard]] Result<ResourceRequest> parse_request(std::string_view text);
[[nodiscard]] std::string to_json(const ResourceRequest& request);

}  // namespace avant
