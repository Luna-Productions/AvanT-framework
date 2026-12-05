// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <string>
#include <vector>

#include "avant/backend.hpp"
#include "avant/capability.hpp"
#include "avant/device.hpp"
#include "avant/host.hpp"

namespace avant {

struct Report {
  std::string avant_version;
  std::string release_stage;
  std::string build;
  std::string generated_at_utc;
  HostInfo host;
  std::vector<BackendProbeResult> backends;
  std::vector<LogicalDevice> logical_devices;
  std::vector<CapabilityRecord> capabilities;
  // Explicit non-claims, restated in every report so a machine-readable
  // consumer cannot read the inventory as a capacity promise.
  std::vector<std::string> boundaries;
};

// Serialized report schema version. Bumped when a field is removed or its
// meaning changes.
inline constexpr std::string_view kReportSchemaVersion = "1";

std::string to_json(const Report& report);
std::string to_text(const Report& report);

// RFC 3339 UTC timestamp, e.g. "2026-12-05T17:40:12Z".
std::string utc_timestamp();

}  // namespace avant
