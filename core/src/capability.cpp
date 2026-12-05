// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/capability.hpp"

#include <array>
#include <string_view>

namespace avant {

std::string_view to_string(Maturity maturity) noexcept {
  switch (maturity) {
    case Maturity::implemented:
      return "implemented";
    case Maturity::partial:
      return "partial";
    case Maturity::proposed:
      return "proposed";
    case Maturity::research:
      return "research";
    case Maturity::not_feasible:
      return "not_feasible";
  }
  return "research";
}

std::string_view to_string(Availability availability) noexcept {
  switch (availability) {
    case Availability::available:
      return "available";
    case Availability::degraded:
      return "degraded";
    case Availability::unavailable:
      return "unavailable";
    case Availability::unknown:
      return "unknown";
  }
  return "unknown";
}

namespace {

// Single source of truth for what AvanT claims. Keep in sync with
// docs/capabilities.md; a test fails if the document and the ledger diverge.
// Evidence must be reproducible: "test:<name>" refers to a CTest case.
constexpr std::array<CapabilityRecord, 21> kLedger{{
    {"core.capability_ledger", "Machine-readable capability ledger with enforced evidence",
     Maturity::implemented, "test:capability.ledger_invariants"},
    {"core.error_model", "Result/Status error values without exceptions on the hot path",
     Maturity::implemented, "test:error.result_and_format"},
    {"core.report_json", "Deterministic JSON report with schema version and escaping",
     Maturity::implemented, "test:report.json_escaping"},
    {"core.session_lifecycle", "Session state machine: created -> probing -> ready -> closed",
     Maturity::implemented, "test:session.lifecycle"},
    {"host.cpu.topology",
     "Logical/physical cores, NUMA nodes, model and selected ISA flags on Linux",
     Maturity::implemented, "test:host.topology_linux"},
    {"host.cpu.topology_fallback", "Logical core count only when /proc or /sys is unavailable",
     Maturity::partial, "test:host.partial_requires_notes"},
    {"host.memory.inventory", "Total/available RAM, page size and 2 MiB huge page count on Linux",
     Maturity::implemented, "test:host.memory_linux"},
    {"backend.cuda.discovery", "CUDA driver API enumeration through dlopen, no SDK link dependency",
     Maturity::partial,
     "test:backends.cuda_absent_reports_unavailable; success path requires "
     "CUDA hardware not present in CI"},
    {"backend.hip.discovery", "HIP runtime enumeration through dlopen, no ROCm link dependency",
     Maturity::partial,
     "test:backends.hip_absent_reports_unavailable; success path requires "
     "ROCm hardware not present in CI"},
    {"backend.vulkan.loader_presence", "Vulkan loader detection and loader API version",
     Maturity::partial, "test:backends.vulkan_presence_only"},
    {"backend.sycl", "SYCL is a compile-time programming model; no runtime probe is possible",
     Maturity::research, "no probe: requires a compiler toolchain decision"},
    {"compute.logical_device_quota",
     "Logical devices validated against physical capacity and isolation", Maturity::implemented,
     "test:device_catalog.rejects_overcommit"},
    {"compute.cpu.execution", "CPU execution backend with explicit resource accounting",
     Maturity::proposed, "milestone M2"},
    {"compute.gpu.execution", "GPU kernel execution through vendor runtimes", Maturity::proposed,
     "milestone M3"},
    {"memory.pooling", "Size-class pools with per-device accounting and hard limits",
     Maturity::proposed, "milestone M2"},
    {"memory.transfer", "Host/device transfers with explicit direction and completion tracking",
     Maturity::proposed, "milestone M3"},
    {"scheduler.placement", "Resource-fit placement with isolation-aware admission",
     Maturity::proposed, "milestone M2"},
    {"profiler.measurement",
     "Measured timings and counters labelled with the device they came from", Maturity::proposed,
     "milestone M4"},
    {"profiler.recommendation", "Bottleneck classification and configuration suggestions",
     Maturity::research, "no validated model yet"},
    {"builder.declarative_config",
     "Declarative compute configuration with validation before allocation", Maturity::proposed,
     "milestone M4"},
    {"capacity.synthetic_physical", "Creating physical CPUs, GPUs, RAM or VRAM in software",
     Maturity::not_feasible, "not a software capability; out of scope permanently"},
}};

}  // namespace

std::span<const CapabilityRecord> capability_ledger() noexcept {
  return kLedger;
}

const CapabilityRecord* find_capability(std::string_view id) noexcept {
  for (const auto& record : kLedger) {
    if (record.id == id) {
      return &record;
    }
  }
  return nullptr;
}

}  // namespace avant
