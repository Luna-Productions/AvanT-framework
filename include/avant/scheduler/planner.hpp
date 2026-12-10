// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "avant/core/result.hpp"
#include "avant/hardware/cpu.hpp"

namespace avant {

struct ResourceRequest {
  std::string workload = "cpu-matmul";
  std::string operation = "matmul";
  std::string framework = "native-library";
  unsigned cpu_cores = 1;
  std::uint64_t ram_bytes = 0;
  unsigned gpu_count = 0;
  std::uint64_t vram_bytes = 0;
};

struct PlanDecision {
  bool feasible = false;
  std::string selected_device;
  std::string selected_backend;
  double effective_cpu_cores = 0.0;
  std::uint64_t effective_ram_bytes = 0;
  std::string capacity_source;
  std::vector<std::string> reasons;
  std::vector<std::string> warnings;
};

// Evaluates a request against measured host capacity and effective
// process/container capacity. This is advisory: it does not reserve resources
// and it cannot create capacity.
[[nodiscard]] Result<PlanDecision> plan(const ResourceRequest& request,
                                       const CpuInfo& cpu);

[[nodiscard]] std::string to_json(const ResourceRequest& request,
                                  const PlanDecision& decision);

}  // namespace avant
