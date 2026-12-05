// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "avant/core/result.hpp"
#include "avant/hardware/cpu.hpp"

namespace avant {

// A logical compute pool is a schedulable view over physical capacity. It is
// not a second device and it never increases measured physical capacity.
struct ComputePool {
  std::string id;
  std::string kind;
  std::string unit;
  std::string backend;
  std::string source;
  std::string physical_source;
  std::uint64_t total_units = 0;
  std::uint64_t available_units = 0;
  double effective_units = 0.0;
  std::uint64_t declared_units = 0;
  std::string capacity_source;
  std::string parent_id;
  bool artificial = false;
  bool available = false;
  std::vector<std::string> workloads;
  std::vector<std::string> framework_adapters;
  std::string detail;
};

// A memory pool names its physical domain. A host-backed logical pool is not
// VRAM and must not be presented as device memory. total_bytes is the physical
// capacity; available_bytes is the effective capacity for this process.
struct MemoryPool {
  std::string id;
  std::string domain;
  std::string source;
  std::uint64_t total_bytes = 0;
  std::uint64_t available_bytes = 0;
  std::uint64_t effective_total_bytes = 0;
  std::uint64_t declared_bytes = 0;
  std::string limit_source;
  std::string parent_id;
  bool artificial = false;
  bool available = false;
  bool virtualized = false;
  std::string detail;
};

struct FrameworkAdapter {
  std::string id;
  std::string status;
  std::string detail;
};

struct FabricReport {
  std::string schema;
  std::string generated_at;
  std::string os;
  std::string architecture;
  CpuInfo cpu;
  std::vector<ComputePool> compute_pools;
  std::vector<MemoryPool> memory_pools;
  std::vector<FrameworkAdapter> framework_adapters;
  std::vector<std::string> workloads;
  std::string definition_schema;
  bool distributed_execution = false;
  bool reservations = false;
  bool cancellation = false;
  std::string telemetry;
  std::vector<std::string> limitations;
};

// Builds the logical fabric from measured physical and effective capacity.
// Unavailable accelerator and device-memory pools are reported explicitly with
// zero capacity rather than omitted or simulated.
[[nodiscard]] Result<FabricReport> discover_fabric();

// A declarative artificial-hardware definition. CPU and host-memory entries
// partition a measured parent pool and are bounded by it. Accelerator and
// non-host memory entries are explicitly simulated: they declare a shape for
// planning and testing, remain unavailable, and never satisfy physical
// requests.
struct ArtificialPoolSpec {
  std::string id;
  std::string kind;
  std::string source;
  std::string parent;
  std::uint64_t units = 0;
  std::uint64_t bytes = 0;
  std::string detail;
};

struct HardwareDefinition {
  std::string schema;
  std::vector<ArtificialPoolSpec> pools;
};

[[nodiscard]] Result<HardwareDefinition> parse_hardware_definition(
    std::string_view text);

// Builds a fabric report from measured capacity and applies the definition.
// The built-in measured pools are retained. Created logical pools are bounded
// by their parent; created simulated pools are marked unavailable.
[[nodiscard]] Result<FabricReport> create_fabric(
    const HardwareDefinition& definition);

[[nodiscard]] std::string to_json(const FabricReport& report);

}  // namespace avant
