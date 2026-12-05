// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>

#include "avant/core/result.hpp"

namespace avant {

struct HostMemory {
  std::uint64_t total_bytes = 0;
  // OS-reported available memory, not a promise that a future allocation will
  // succeed. Consumers must treat this as a snapshot.
  std::uint64_t available_bytes = 0;
};

struct CpuInfo {
  std::string architecture;
  unsigned logical_cores = 0;
  HostMemory host_memory;
};

// Discovers host CPU and host memory only. Accelerator discovery is a separate
// backend responsibility and is not implied by a successful CPU probe.
[[nodiscard]] Result<CpuInfo> discover_cpu();

}  // namespace avant
