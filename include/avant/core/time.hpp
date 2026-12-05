// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string>

namespace avant {

// UTC timestamp in RFC 3339 form, for example 2026-12-05T17:00:00Z.
[[nodiscard]] std::string utc_now_iso8601();

}  // namespace avant
