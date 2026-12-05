// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/fabric/fabric.hpp"

#include <cmath>
#include <sstream>
#include <string>
#include <string_view>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/scheduler/registry.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

std::string os_name() {
#if defined(__linux__)
  return "linux";
#elif defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "unknown";
#endif
}

void write_strings(std::ostringstream& out,
                   const std::vector<std::string>& values,
                   std::string_view indent) {
  out << "[\n";
  for (std::size_t index = 0; index < values.size(); ++index) {
    out << indent << "  " << json::quote(values[index])
        << (index + 1 == values.size() ? "\n" : ",\n");
  }
  out << indent << "]";
}

}  // namespace

Result<FabricReport> discover_fabric() {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }

  FabricReport report;
  report.schema = std::string(kFabricSchema);
  report.generated_at = utc_now_iso8601();
  report.os = os_name();
  report.architecture = cpu.value().architecture;
  report.cpu = cpu.value();
  for (const auto& workload : workloads()) {
    report.workloads.push_back(workload.id);
  }
  report.telemetry = "process-local";
  const double reported_cores =
      report.cpu.effective_cores > 0.0 || report.cpu.cpu_quota_limited
          ? report.cpu.effective_cores
          : static_cast<double>(report.cpu.logical_cores);
  const double effective_cores =
      std::isfinite(reported_cores) ? reported_cores : 0.0;
  const std::uint64_t effective_units =
      effective_cores > 0.0
          ? static_cast<std::uint64_t>(
                std::max(1.0, std::floor(effective_cores)))
          : 0;
  report.compute_pools = {
      {
          .id = "cpu-ai",
          .kind = "ai-compute",
          .unit = "worker-thread",
          .backend = "cpu-matmul",
          .source = "physical",
          .physical_source = "cpu",
          .total_units = report.cpu.logical_cores,
          .available_units = effective_units,
          .effective_units = effective_cores,
          .capacity_source = report.cpu.cpu_limit_source,
          .available = effective_cores > 0.0,
          .workloads = {"cpu-matmul"},
          .framework_adapters = {"native-cli"},
          .detail =
              "Logical AI compute over measured host CPU. One unit is one "
              "worker thread; available units reflect the effective "
              "process/container quota. This is not a GPU or an accelerator "
              "claim.",
      },
      {
          .id = "accelerator-ai",
          .kind = "ai-compute",
          .unit = "accelerator",
          .backend = "",
          .source = "physical",
          .physical_source = "accelerator",
          .total_units = 0,
          .available_units = 0,
          .effective_units = 0.0,
          .capacity_source = "unavailable",
          .available = false,
          .workloads = {},
          .framework_adapters = {},
          .detail =
              "No GPU or accelerator discovery and execution backend is "
              "compiled in this build. No accelerator capacity is reported.",
      },
  };
  const auto& memory = report.cpu.host_memory;
  report.memory_pools = {
      {
          .id = "host-ai-memory",
          .domain = "host_ram",
          .source = "physical",
          .total_bytes = memory.total_bytes,
          .available_bytes = memory.effective_available_bytes,
          .effective_total_bytes = memory.effective_total_bytes,
          .limit_source = memory.limit_source,
          .available = memory.available_known,
          .virtualized = false,
          .detail =
              "Logical AI memory requests draw from measured host RAM subject "
              "to effective process/container limits. This is host-backed "
              "memory, not device VRAM.",
      },
      {
          .id = "pinned-host-memory",
          .domain = "pinned_host",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .limit_source = "unavailable",
          .available = false,
          .virtualized = false,
          .detail =
              "Pinned host memory is not implemented. No page-locked "
              "allocation path or accounting is claimed.",
      },
      {
          .id = "device-ai-memory",
          .domain = "device_memory",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .limit_source = "unavailable",
          .available = false,
          .virtualized = false,
          .detail =
              "No accelerator device-memory backend is available. Device "
              "memory is not emulated with host RAM.",
      },
      {
          .id = "unified-ai-memory",
          .domain = "unified_memory",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .limit_source = "unavailable",
          .available = false,
          .virtualized = false,
          .detail =
              "Unified memory is not implemented. No unified allocator is "
              "claimed.",
      },
      {
          .id = "peer-ai-memory",
          .domain = "peer_memory",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .limit_source = "unavailable",
          .available = false,
          .virtualized = false,
          .detail =
              "Peer memory is not implemented. No peer allocator is claimed.",
      },
  };
  report.framework_adapters.clear();
  for (const auto& adapter : framework_adapters()) {
    report.framework_adapters.push_back(
        {adapter.id, adapter.status, adapter.detail});
  }
  report.reservations = true;
  report.cancellation = true;
  report.limitations = {
      "Logical pools are scheduling and accounting views over measured "
      "physical capacity; they do not create CPUs, GPUs, RAM or VRAM.",
      "Host RAM is not device memory and is never reported as VRAM.",
      "Capacity values are snapshots. The reservation implementation is "
      "process-local and is not a machine-wide or distributed lease.",
      "Pinned, unified and peer memory domains remain unavailable.",
      "Distributed execution, network transport and multi-node collectives "
      "are not implemented.",
      "No CUDA, ROCm, Vulkan, PyTorch or other framework compatibility is "
      "claimed by this report.",
  };
  return report;
}

std::string to_json(const FabricReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(report.generated_at) << ",\n";
  out << "  \"host\": {\n";
  out << "    \"os\": " << json::quote(report.os) << ",\n";
  out << "    \"architecture\": " << json::quote(report.architecture) << "\n";
  out << "  },\n";
  out << "  \"cpu\": {\n";
  out << "    \"logical_cores\": " << report.cpu.logical_cores << ",\n";
  out << "    \"affinity_cores\": " << report.cpu.affinity_cores << ",\n";
  out << "    \"effective_cpu_cores\": " << report.cpu.effective_cores << ",\n";
  out << "    \"cpu_limit_source\": "
      << json::quote(report.cpu.cpu_limit_source) << ",\n";
  out << "    \"host_memory\": {\n";
  out << "      \"total_bytes\": " << report.cpu.host_memory.total_bytes
      << ",\n";
  out << "      \"available_bytes\": "
      << report.cpu.host_memory.available_bytes << ",\n";
  out << "      \"effective_total_bytes\": "
      << report.cpu.host_memory.effective_total_bytes << ",\n";
  out << "      \"effective_available_bytes\": "
      << report.cpu.host_memory.effective_available_bytes << ",\n";
  out << "      \"limit_source\": "
      << json::quote(report.cpu.host_memory.limit_source) << "\n";
  out << "    }\n";
  out << "  },\n";
  out << "  \"compute_pools\": [\n";
  for (std::size_t index = 0; index < report.compute_pools.size(); ++index) {
    const auto& pool = report.compute_pools[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(pool.id) << ",\n";
    out << "      \"kind\": " << json::quote(pool.kind) << ",\n";
    out << "      \"unit\": " << json::quote(pool.unit) << ",\n";
    out << "      \"backend\": " << json::quote(pool.backend) << ",\n";
    out << "      \"source\": " << json::quote(pool.source) << ",\n";
    out << "      \"physical_source\": " << json::quote(pool.physical_source)
        << ",\n";
    out << "      \"total_units\": " << pool.total_units << ",\n";
    out << "      \"available_units\": " << pool.available_units << ",\n";
    out << "      \"effective_units\": " << pool.effective_units << ",\n";
    out << "      \"capacity_source\": " << json::quote(pool.capacity_source)
        << ",\n";
    out << "      \"available\": " << (pool.available ? "true" : "false")
        << ",\n";
    out << "      \"workloads\": ";
    write_strings(out, pool.workloads, "      ");
    out << ",\n";
    out << "      \"framework_adapters\": ";
    write_strings(out, pool.framework_adapters, "      ");
    out << ",\n";
    out << "      \"detail\": " << json::quote(pool.detail) << "\n";
    out << "    }" << (index + 1 == report.compute_pools.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"memory_pools\": [\n";
  for (std::size_t index = 0; index < report.memory_pools.size(); ++index) {
    const auto& pool = report.memory_pools[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(pool.id) << ",\n";
    out << "      \"domain\": " << json::quote(pool.domain) << ",\n";
    out << "      \"source\": " << json::quote(pool.source) << ",\n";
    out << "      \"total_bytes\": " << pool.total_bytes << ",\n";
    out << "      \"available_bytes\": " << pool.available_bytes << ",\n";
    out << "      \"effective_total_bytes\": " << pool.effective_total_bytes
        << ",\n";
    out << "      \"limit_source\": " << json::quote(pool.limit_source)
        << ",\n";
    out << "      \"available\": " << (pool.available ? "true" : "false")
        << ",\n";
    out << "      \"virtualized\": " << (pool.virtualized ? "true" : "false")
        << ",\n";
    out << "      \"detail\": " << json::quote(pool.detail) << "\n";
    out << "    }"
        << (index + 1 == report.memory_pools.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"framework_adapters\": [\n";
  for (std::size_t index = 0; index < report.framework_adapters.size();
       ++index) {
    const auto& adapter = report.framework_adapters[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(adapter.id) << ",\n";
    out << "      \"status\": " << json::quote(adapter.status) << ",\n";
    out << "      \"detail\": " << json::quote(adapter.detail) << "\n";
    out << "    }"
        << (index + 1 == report.framework_adapters.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"capabilities\": {\n";
  out << "    \"workloads\": ";
  write_strings(out, report.workloads, "    ");
  out << ",\n";
  out << "    \"distributed_execution\": "
      << (report.distributed_execution ? "true" : "false") << ",\n";
  out << "    \"reservations\": " << (report.reservations ? "true" : "false")
      << ",\n";
  out << "    \"reservation_scope\": \"process-local\",\n";
  out << "    \"cancellation\": " << (report.cancellation ? "true" : "false")
      << ",\n";
  out << "    \"telemetry\": " << json::quote(report.telemetry) << "\n";
  out << "  },\n";
  out << "  \"allocation\": {\n";
  out << "    \"reservation_supported\": true,\n";
  out << "    \"reservation_scope\": \"process-local\",\n";
  out << "    \"oversubscription\": false,\n";
  out << "    \"capacity_basis\": \"effective_snapshot\"\n";
  out << "  },\n";
  out << "  \"limitations\": " << json::array(report.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
