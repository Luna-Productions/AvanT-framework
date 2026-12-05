// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/hardware/capabilities.hpp"

#include <sstream>
#include <string>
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
  report.backends = {
      {"cpu", true,
       "Host CPU discovery is available. Workload execution is not implemented in this milestone."},
      {"gpu", false,
       "No GPU discovery or GPU execution backend is compiled in this build. "
       "No GPU capacity is reported."},
  };
  report.limitations = {
      "This report contains measured host CPU and host RAM only.",
      "Host RAM is not device VRAM and is never reported as VRAM.",
      "No simulated or virtual capacity is included.",
      "GPU, memory engine, runtime, profiler and distributed execution are "
      "not implemented in this milestone.",
  };
  return report;
}

std::string to_json(const CapabilityReport& report) {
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
  out << "      \"total_bytes\": " << report.cpu.host_memory.total_bytes << ",\n";
  out << "      \"available_bytes\": " << report.cpu.host_memory.available_bytes
      << "\n";
  out << "    }\n";
  out << "  },\n";
  out << "  \"backends\": [\n";
  for (std::size_t index = 0; index < report.backends.size(); ++index) {
    const auto& backend = report.backends[index];
    out << "    {\n";
    out << "      \"id\": " << quoted(backend.id) << ",\n";
    out << "      \"available\": " << (backend.available ? "true" : "false")
        << ",\n";
    out << "      \"detail\": " << quoted(backend.detail) << "\n";
    out << "    }" << (index + 1 == report.backends.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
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
