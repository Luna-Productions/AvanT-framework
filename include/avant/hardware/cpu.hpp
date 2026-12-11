// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "avant/core/result.hpp"

namespace avant {

// Host memory is the physical machine view. Effective memory is the view of
// this process after affinity, cgroup or other process limits. They are
// deliberately separate so a container never inherits the host's full capacity.
struct HostMemory {
  std::uint64_t total_bytes = 0;
  std::uint64_t available_bytes = 0;
  bool total_known = false;
  bool available_known = false;

  std::uint64_t effective_total_bytes = 0;
  std::uint64_t effective_available_bytes = 0;
  bool memory_limited = false;
  std::uint64_t current_usage_bytes = 0;
  bool usage_known = false;
  std::string limit_source;
};

// CPU capacity has three distinct layers: physical online cores, the cores
// this process is allowed to run on, and the fractional quota the scheduler
// enforces. effective_cores may be 0.5; it must not be rounded to 1.
struct CpuInfo {
  std::string architecture;
  unsigned logical_cores = 0;
  unsigned affinity_cores = 0;
  double effective_cores = 0.0;
  bool cpu_quota_limited = false;
  std::uint64_t cpu_quota_us = 0;
  std::uint64_t cpu_period_us = 0;
  std::string cpu_limit_source;
  std::string affinity_source;
  std::vector<std::string> features;
  std::string feature_source;
  HostMemory host_memory;
};

[[nodiscard]] inline bool has_cpu_feature(const CpuInfo& info,
                                          std::string_view feature) {
  for (const auto& candidate : info.features) {
    if (candidate == feature) {
      return true;
    }
  }
  return false;
}

// Effective CPU capacity is zero when a cgroup quota is present but exhausted.
// Only an absent quota falls back to the logical-core count.
[[nodiscard]] inline double effective_cpu_cores(const CpuInfo& info) noexcept {
  if (info.effective_cores > 0.0 || info.cpu_quota_limited) {
    return info.effective_cores;
  }
  return static_cast<double>(info.logical_cores);
}

// Discovers host CPU, process CPU availability and effective host memory.
// Accelerator discovery is a separate backend responsibility.
[[nodiscard]] Result<CpuInfo> discover_cpu();

}  // namespace avant
