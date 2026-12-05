// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/fabric/fabric.hpp"

#include <sstream>
#include <string_view>

#include "avant/core/time.hpp"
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

std::string escape_json(std::string_view value) {
  std::ostringstream escaped;
  for (const unsigned char character : value) {
    switch (character) {
      case '"':
        escaped << "\\\"";
        break;
      case '\\':
        escaped << "\\\\";
        break;
      case '\b':
        escaped << "\\b";
        break;
      case '\f':
        escaped << "\\f";
        break;
      case '\n':
        escaped << "\\n";
        break;
      case '\r':
        escaped << "\\r";
        break;
      case '\t':
        escaped << "\\t";
        break;
      default:
        if (character < 0x20) {
          constexpr char kHex[] = "0123456789abcdef";
          escaped << "\\u00" << kHex[(character >> 4) & 0x0f]
                  << kHex[character & 0x0f];
        } else {
          escaped << static_cast<char>(character);
        }
        break;
    }
  }
  return escaped.str();
}

std::string quoted(std::string_view value) {
  return "\"" + escape_json(value) + "\"";
}

void write_strings(std::ostringstream& out,
                   const std::vector<std::string>& values,
                   std::string_view indent) {
  out << "[\n";
  for (std::size_t index = 0; index < values.size(); ++index) {
    out << indent << "  " << quoted(values[index])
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
  report.workloads = {"cpu-matmul"};
  report.telemetry = "process-local";
  report.compute_pools = {
      {
          .id = "cpu-ai",
          .kind = "ai-compute",
          .unit = "worker-thread",
          .backend = "cpu-matmul",
          .source = "physical",
          .physical_source = "cpu",
          .total_units = report.cpu.logical_cores,
          .available_units = report.cpu.logical_cores,
          .available = true,
          .workloads = {"cpu-matmul"},
          .framework_adapters = {"native-cli"},
          .detail =
              "Logical AI compute over measured host CPU. One unit is one "
              "worker thread; throughput depends on the host and workload. "
              "This is not a GPU or an accelerator claim.",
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
          .available = false,
          .workloads = {},
          .framework_adapters = {},
          .detail =
              "No GPU or accelerator discovery and execution backend is "
              "compiled in this build. No accelerator capacity is reported.",
      },
  };
  report.memory_pools = {
      {
          .id = "host-ai-memory",
          .domain = "host_ram",
          .source = "physical",
          .total_bytes = report.cpu.host_memory.total_bytes,
          .available_bytes = report.cpu.host_memory.available_bytes,
          .available = true,
          .virtualized = false,
          .detail =
              "Logical AI memory requests draw from measured host RAM. This "
              "is host-backed memory, not device VRAM.",
      },
      {
          .id = "device-ai-memory",
          .domain = "device_memory",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .available = false,
          .virtualized = false,
          .detail =
              "No accelerator device-memory backend is available. Device "
              "memory is not emulated with host RAM.",
      },
  };
  report.framework_adapters = {
      {"native-cli", "implemented",
       "Versioned JSON contracts through the avant process boundary."},
      {"pytorch", "proposed",
       "Requires a real backend adapter. No torch.cuda compatibility is "
       "claimed."},
  };
  report.limitations = {
      "Logical pools are scheduling and accounting views over measured "
      "physical capacity; they do not create CPUs, GPUs, RAM or VRAM.",
      "Host RAM is not device memory and is never reported as VRAM.",
      "Capacity values are snapshots. No reservation lease is created.",
      "Distributed execution, network transport and multi-node collectives "
      "are not implemented.",
      "Cancellation and timeout are not implemented in the runtime.",
      "No CUDA, ROCm, Vulkan, PyTorch or other framework compatibility is "
      "claimed by this report.",
  };
  return report;
}

std::string to_json(const FabricReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << quoted(report.schema) << ",\n";
  out << "  \"generated_at\": " << quoted(report.generated_at) << ",\n";
  out << "  \"host\": {\n";
  out << "    \"os\": " << quoted(report.os) << ",\n";
  out << "    \"architecture\": " << quoted(report.architecture) << "\n";
  out << "  },\n";
  out << "  \"cpu\": {\n";
  out << "    \"logical_cores\": " << report.cpu.logical_cores << ",\n";
  out << "    \"host_memory\": {\n";
  out << "      \"total_bytes\": " << report.cpu.host_memory.total_bytes
      << ",\n";
  out << "      \"available_bytes\": " << report.cpu.host_memory.available_bytes
      << "\n";
  out << "    }\n";
  out << "  },\n";
  out << "  \"compute_pools\": [\n";
  for (std::size_t index = 0; index < report.compute_pools.size(); ++index) {
    const auto& pool = report.compute_pools[index];
    out << "    {\n";
    out << "      \"id\": " << quoted(pool.id) << ",\n";
    out << "      \"kind\": " << quoted(pool.kind) << ",\n";
    out << "      \"unit\": " << quoted(pool.unit) << ",\n";
    out << "      \"backend\": " << quoted(pool.backend) << ",\n";
    out << "      \"source\": " << quoted(pool.source) << ",\n";
    out << "      \"physical_source\": " << quoted(pool.physical_source)
        << ",\n";
    out << "      \"total_units\": " << pool.total_units << ",\n";
    out << "      \"available_units\": " << pool.available_units << ",\n";
    out << "      \"available\": " << (pool.available ? "true" : "false")
        << ",\n";
    out << "      \"workloads\": ";
    write_strings(out, pool.workloads, "      ");
    out << ",\n";
    out << "      \"framework_adapters\": ";
    write_strings(out, pool.framework_adapters, "      ");
    out << ",\n";
    out << "      \"detail\": " << quoted(pool.detail) << "\n";
    out << "    }" << (index + 1 == report.compute_pools.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"memory_pools\": [\n";
  for (std::size_t index = 0; index < report.memory_pools.size(); ++index) {
    const auto& pool = report.memory_pools[index];
    out << "    {\n";
    out << "      \"id\": " << quoted(pool.id) << ",\n";
    out << "      \"domain\": " << quoted(pool.domain) << ",\n";
    out << "      \"source\": " << quoted(pool.source) << ",\n";
    out << "      \"total_bytes\": " << pool.total_bytes << ",\n";
    out << "      \"available_bytes\": " << pool.available_bytes << ",\n";
    out << "      \"available\": " << (pool.available ? "true" : "false")
        << ",\n";
    out << "      \"virtualized\": " << (pool.virtualized ? "true" : "false")
        << ",\n";
    out << "      \"detail\": " << quoted(pool.detail) << "\n";
    out << "    }"
        << (index + 1 == report.memory_pools.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"framework_adapters\": [\n";
  for (std::size_t index = 0; index < report.framework_adapters.size();
       ++index) {
    const auto& adapter = report.framework_adapters[index];
    out << "    {\n";
    out << "      \"id\": " << quoted(adapter.id) << ",\n";
    out << "      \"status\": " << quoted(adapter.status) << ",\n";
    out << "      \"detail\": " << quoted(adapter.detail) << "\n";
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
  out << "    \"cancellation\": " << (report.cancellation ? "true" : "false")
      << ",\n";
  out << "    \"telemetry\": " << quoted(report.telemetry) << "\n";
  out << "  },\n";
  out << "  \"allocation\": {\n";
  out << "    \"reservation_supported\": false,\n";
  out << "    \"oversubscription\": false,\n";
  out << "    \"capacity_basis\": \"measured_snapshot\"\n";
  out << "  },\n";
  out << "  \"limitations\": [\n";
  for (std::size_t index = 0; index < report.limitations.size(); ++index) {
    out << "    " << quoted(report.limitations[index])
        << (index + 1 == report.limitations.size() ? "\n" : ",\n");
  }
  out << "  ]\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
