// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/hardware/capabilities.hpp"

#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "avant/compute/operations.hpp"
#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

std::string os_name() {
#if defined(__ANDROID__)
  return "android";
#elif defined(__linux__)
  return "linux";
#elif defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "unknown";
#endif
}

}  // namespace

Result<CapabilityReport> discover_capabilities() {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }

  CapabilityReport report;
  report.schema = std::string(kCapabilitiesSchema);
  report.generated_at = utc_now_iso8601();
  report.os = os_name();
  report.architecture = cpu.value().architecture;
  report.cpu = cpu.value();
  auto gpus = discover_gpus();
  if (gpus.ok()) {
    report.gpus = std::move(gpus.value());
  } else {
    report.gpus.schema = std::string(kGpuReportSchema);
    report.gpus.generated_at = report.generated_at;
    report.gpus.os = report.os;
    report.gpus.source = "unavailable";
    report.gpus.limitations.push_back(
        "Physical GPU discovery failed: " + gpus.status().to_string());
  }
  const auto& catalog = compute::operation_catalog();
  const std::string gpu_detail =
      report.gpus.physical_gpus.empty()
          ? "No physical display controller was discovered. No GPU execution "
            "backend is compiled in this build."
          : std::to_string(report.gpus.physical_gpus.size()) +
                " physical display controller(s) discovered; no GPU execution "
                "backend is compiled in this build, so no GPU work can be "
                "scheduled.";
  report.backends = {
      {"cpu", true,
       "Host CPU discovery and the deterministic cpu-matmul runtime are "
       "available."},
      {"cpu-kernel", true,
       "Host CPU tensor kernels are available for " +
           std::to_string(catalog.size()) +
           " registered operations. Execution is software on a CPU, not GPU "
           "acceleration."},
      {"gpu", false, gpu_detail},
  };
  report.limitations = {
      "This report separates physical host capacity from effective "
      "process/container capacity.",
      "Host RAM is not device VRAM and is never reported as VRAM.",
      "Pinned, unified and peer memory domains are not implemented.",
      "No simulated or virtual capacity is included.",
      "Physical GPUs may be discovered, but no GPU execution, device-memory "
      "allocation, profiler or distributed execution backend is implemented in "
      "this milestone.",
      "CPU tensor kernels are scalar C++ loops; no vendor math library or "
      "generated accelerator code is used.",
  };
  return report;
}

std::string to_json(const CapabilityReport& report) {
  const auto& memory = report.cpu.host_memory;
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
  out << "    \"cpu_quota_limited\": "
      << (report.cpu.cpu_quota_limited ? "true" : "false") << ",\n";
  out << "    \"cpu_quota_us\": " << report.cpu.cpu_quota_us << ",\n";
  out << "    \"cpu_period_us\": " << report.cpu.cpu_period_us << ",\n";
  out << "    \"cpu_limit_source\": "
      << json::quote(report.cpu.cpu_limit_source) << ",\n";
  out << "    \"affinity_source\": "
      << json::quote(report.cpu.affinity_source) << ",\n";
  out << "    \"features\": " << json::array(report.cpu.features) << ",\n";
  out << "    \"feature_source\": "
      << json::quote(report.cpu.feature_source) << ",\n";
  out << "    \"host_memory\": {\n";
  out << "      \"total_bytes\": " << memory.total_bytes << ",\n";
  out << "      \"available_bytes\": " << memory.available_bytes << ",\n";
  out << "      \"total_known\": " << (memory.total_known ? "true" : "false")
      << ",\n";
  out << "      \"available_known\": "
      << (memory.available_known ? "true" : "false") << ",\n";
  out << "      \"effective_total_bytes\": " << memory.effective_total_bytes
      << ",\n";
  out << "      \"effective_available_bytes\": "
      << memory.effective_available_bytes << ",\n";
  out << "      \"memory_limited\": "
      << (memory.memory_limited ? "true" : "false") << ",\n";
  out << "      \"current_usage_bytes\": " << memory.current_usage_bytes
      << ",\n";
  out << "      \"usage_known\": "
      << (memory.usage_known ? "true" : "false") << ",\n";
  out << "      \"limit_source\": " << json::quote(memory.limit_source) << "\n";
  out << "    }\n";
  out << "  },\n";
  out << "  \"gpus\": " << to_json(report.gpus) << ",\n";
  out << "  \"backends\": [\n";
  for (std::size_t index = 0; index < report.backends.size(); ++index) {
    const auto& backend = report.backends[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(backend.id) << ",\n";
    out << "      \"available\": " << (backend.available ? "true" : "false")
        << ",\n";
    out << "      \"detail\": " << json::quote(backend.detail) << "\n";
    out << "    }" << (index + 1 == report.backends.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"limitations\": " << json::array(report.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
