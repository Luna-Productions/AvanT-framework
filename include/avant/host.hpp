// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "avant/capability.hpp"

namespace avant {

struct CpuTopology {
  std::uint32_t logical_cores{0};
  std::uint32_t physical_cores{0};
  std::uint32_t numa_nodes{0};
  std::string model;
  // Selected ISA features relevant to backend and kernel selection; this is
  // not the full kernel feature list.
  std::vector<std::string> isa_features;
};

struct MemoryInfo {
  std::uint64_t total_bytes{0};
  std::uint64_t available_bytes{0};
  std::uint64_t page_size_bytes{0};
  std::uint64_t hugepages_2m{0};
};

struct HostInfo {
  CpuTopology cpu;
  MemoryInfo memory;
  Maturity discovery{Maturity::proposed};
  // What could not be read, and why. Empty when discovery is complete.
  std::string notes;
};

// Reads host topology from the operating system. Values that cannot be
// discovered stay at zero and are named in HostInfo::notes; nothing is
// estimated or extrapolated from a different platform.
HostInfo probe_host();

}  // namespace avant
