// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string>
#include <vector>

#include "avant/core/result.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/hardware/gpu.hpp"

namespace avant {

struct BackendCapability {
  std::string id;
  bool available = false;
  std::string detail;
};

struct CapabilityReport {
  std::string schema;
  std::string generated_at;
  std::string os;
  std::string architecture;
  CpuInfo cpu;
  GpuReport gpus;
  std::vector<BackendCapability> backends;
  std::vector<std::string> limitations;
};

// Builds a report from measured host capabilities. It never synthesizes a
// device or reports simulated capacity as physical capacity.
[[nodiscard]] Result<CapabilityReport> discover_capabilities();

[[nodiscard]] std::string to_json(const CapabilityReport& report);

}  // namespace avant
