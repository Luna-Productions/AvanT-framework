// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/report.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>
#include <vector>

namespace avant {
namespace {

void append_escaped(std::string& out, std::string_view text) {
  for (const char raw : text) {
    const auto character = static_cast<unsigned char>(raw);
    switch (character) {
      case '"':
        out.append("\\\"");
        break;
      case '\\':
        out.append("\\\\");
        break;
      case '\n':
        out.append("\\n");
        break;
      case '\r':
        out.append("\\r");
        break;
      case '\t':
        out.append("\\t");
        break;
      case '\b':
        out.append("\\b");
        break;
      case '\f':
        out.append("\\f");
        break;
      default:
        if (character < 0x20U) {
          std::array<char, 8> buffer{};
          const int written = std::snprintf(buffer.data(), buffer.size(), "\\u%04x",
                                            static_cast<unsigned>(character));
          if (written > 0) {
            out.append(buffer.data(), static_cast<std::size_t>(written));
          }
        } else {
          out.push_back(raw);
        }
        break;
    }
  }
}

void append_string(std::string& out, std::string_view value) {
  out.push_back('"');
  append_escaped(out, value);
  out.push_back('"');
}

void append_indent(std::string& out, int level) {
  out.append(static_cast<std::size_t>(level) * 2U, ' ');
}

void append_uint(std::string& out, std::uint64_t value) {
  std::array<char, 32> buffer{};
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  out.append(buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data()));
}

void append_double(std::string& out, double value) {
  std::array<char, 64> buffer{};
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                    std::chars_format::fixed, 6);
  out.append(buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data()));
}

void append_string_array(std::string& out, const std::vector<std::string>& values, int level) {
  if (values.empty()) {
    out.append("[]");
    return;
  }
  out.append("[\n");
  for (std::size_t index = 0; index < values.size(); ++index) {
    append_indent(out, level + 1);
    append_string(out, values[index]);
    out.append(index + 1 == values.size() ? "\n" : ",\n");
  }
  append_indent(out, level);
  out.push_back(']');
}

void write_host(std::string& out, const HostInfo& host, int level) {
  out.append("{\n");
  append_indent(out, level + 1);
  out.append("\"cpu\": {\n");
  append_indent(out, level + 2);
  out.append("\"logical_cores\": ");
  append_uint(out, host.cpu.logical_cores);
  out.append(",\n");
  append_indent(out, level + 2);
  out.append("\"physical_cores\": ");
  append_uint(out, host.cpu.physical_cores);
  out.append(",\n");
  append_indent(out, level + 2);
  out.append("\"numa_nodes\": ");
  append_uint(out, host.cpu.numa_nodes);
  out.append(",\n");
  append_indent(out, level + 2);
  out.append("\"model\": ");
  append_string(out, host.cpu.model);
  out.append(",\n");
  append_indent(out, level + 2);
  out.append("\"isa_features\": ");
  append_string_array(out, host.cpu.isa_features, level + 2);
  out.push_back('\n');
  append_indent(out, level + 1);
  out.append("},\n");

  append_indent(out, level + 1);
  out.append("\"memory\": {\n");
  append_indent(out, level + 2);
  out.append("\"total_bytes\": ");
  append_uint(out, host.memory.total_bytes);
  out.append(",\n");
  append_indent(out, level + 2);
  out.append("\"available_bytes\": ");
  append_uint(out, host.memory.available_bytes);
  out.append(",\n");
  append_indent(out, level + 2);
  out.append("\"page_size_bytes\": ");
  append_uint(out, host.memory.page_size_bytes);
  out.append(",\n");
  append_indent(out, level + 2);
  out.append("\"hugepages_2m\": ");
  append_uint(out, host.memory.hugepages_2m);
  out.push_back('\n');
  append_indent(out, level + 1);
  out.append("},\n");

  append_indent(out, level + 1);
  out.append("\"discovery\": ");
  append_string(out, to_string(host.discovery));
  out.append(",\n");
  append_indent(out, level + 1);
  out.append("\"notes\": ");
  append_string(out, host.notes);
  out.push_back('\n');
  append_indent(out, level);
  out.push_back('}');
}

void write_devices(std::string& out, const std::vector<PhysicalDevice>& devices, int level) {
  if (devices.empty()) {
    out.append("[]");
    return;
  }
  out.append("[\n");
  for (std::size_t index = 0; index < devices.size(); ++index) {
    const auto& device = devices[index];
    append_indent(out, level + 1);
    out.append("{\n");
    append_indent(out, level + 2);
    out.append("\"backend\": ");
    append_string(out, to_string(device.backend));
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"index\": ");
    append_uint(out, device.index);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"kind\": ");
    append_string(out, to_string(device.kind));
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"name\": ");
    append_string(out, device.name);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"memory_bytes\": ");
    append_uint(out, device.memory_bytes);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"driver_version\": ");
    append_string(out, device.driver_version);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"compute_capability\": ");
    if (device.compute_capability.has_value()) {
      out.append("{\"major\": ");
      append_uint(out, device.compute_capability->major);
      out.append(", \"minor\": ");
      append_uint(out, device.compute_capability->minor);
      out.push_back('}');
    } else {
      out.append("null");
    }
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"max_isolation\": ");
    append_string(out, to_string(device.max_isolation));
    out.push_back('\n');
    append_indent(out, level + 1);
    out.push_back('}');
    out.append(index + 1 == devices.size() ? "\n" : ",\n");
  }
  append_indent(out, level);
  out.push_back(']');
}

void write_backends(std::string& out, const std::vector<BackendProbeResult>& backends, int level) {
  if (backends.empty()) {
    out.append("[]");
    return;
  }
  out.append("[\n");
  for (std::size_t index = 0; index < backends.size(); ++index) {
    const auto& backend = backends[index];
    append_indent(out, level + 1);
    out.append("{\n");
    append_indent(out, level + 2);
    out.append("\"backend\": ");
    append_string(out, to_string(backend.backend));
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"availability\": ");
    append_string(out, to_string(backend.availability));
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"discovery\": ");
    append_string(out, to_string(backend.discovery));
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"execution\": ");
    append_string(out, to_string(backend.execution));
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"runtime_library\": ");
    append_string(out, backend.runtime_library);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"detail\": ");
    append_string(out, backend.detail);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"devices\": ");
    write_devices(out, backend.devices, level + 2);
    out.push_back('\n');
    append_indent(out, level + 1);
    out.push_back('}');
    out.append(index + 1 == backends.size() ? "\n" : ",\n");
  }
  append_indent(out, level);
  out.push_back(']');
}

void write_logical_devices(std::string& out, const std::vector<LogicalDevice>& devices, int level) {
  if (devices.empty()) {
    out.append("[]");
    return;
  }
  out.append("[\n");
  for (std::size_t index = 0; index < devices.size(); ++index) {
    const auto& device = devices[index];
    append_indent(out, level + 1);
    out.append("{\n");
    append_indent(out, level + 2);
    out.append("\"name\": ");
    append_string(out, device.name);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"backend\": ");
    append_string(out, to_string(device.backend));
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"physical_index\": ");
    append_uint(out, device.physical_index);
    out.append(",\n");
    append_indent(out, level + 2);
    out.append("\"quota\": {\"memory_bytes\": ");
    append_uint(out, device.quota.memory_bytes);
    out.append(", \"compute_fraction\": ");
    append_double(out, device.quota.compute_fraction);
    out.append("},\n");
    append_indent(out, level + 2);
    out.append("\"isolation\": ");
    append_string(out, to_string(device.isolation));
    out.push_back('\n');
    append_indent(out, level + 1);
    out.push_back('}');
    out.append(index + 1 == devices.size() ? "\n" : ",\n");
  }
  append_indent(out, level);
  out.push_back(']');
}

void write_capabilities(std::string& out, const std::vector<CapabilityRecord>& capabilities,
                        int level) {
  if (capabilities.empty()) {
    out.append("[]");
    return;
  }
  out.append("[\n");
  for (std::size_t index = 0; index < capabilities.size(); ++index) {
    const auto& capability = capabilities[index];
    append_indent(out, level + 1);
    out.append("{\"id\": ");
    append_string(out, capability.id);
    out.append(", \"maturity\": ");
    append_string(out, to_string(capability.maturity));
    out.append(", \"evidence\": ");
    append_string(out, capability.evidence);
    out.append(", \"summary\": ");
    append_string(out, capability.summary);
    out.push_back('}');
    out.append(index + 1 == capabilities.size() ? "\n" : ",\n");
  }
  append_indent(out, level);
  out.push_back(']');
}

std::string human_bytes(std::uint64_t bytes) {
  constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
  constexpr double kMiB = 1024.0 * 1024.0;
  std::array<char, 64> buffer{};
  if (static_cast<double>(bytes) >= kGiB) {
    const int written =
        std::snprintf(buffer.data(), buffer.size(), "%.1f GiB", static_cast<double>(bytes) / kGiB);
    if (written > 0) {
      return std::string(buffer.data(), static_cast<std::size_t>(written));
    }
  }
  const int written =
      std::snprintf(buffer.data(), buffer.size(), "%.1f MiB", static_cast<double>(bytes) / kMiB);
  if (written > 0) {
    return std::string(buffer.data(), static_cast<std::size_t>(written));
  }
  return std::to_string(bytes) + " B";
}

}  // namespace

std::string utc_timestamp() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
  std::tm broken_down{};
#if defined(_WIN32)
  gmtime_s(&broken_down, &seconds);
#else
  gmtime_r(&seconds, &broken_down);
#endif
  std::array<char, 32> buffer{};
  const std::size_t written =
      std::strftime(buffer.data(), buffer.size(), "%Y-%m-%dT%H:%M:%SZ", &broken_down);
  return std::string(buffer.data(), written);
}

std::string to_json(const Report& report) {
  std::string out;
  out.reserve(8192);
  out.append("{\n  \"schema_version\": ");
  append_string(out, kReportSchemaVersion);
  out.append(",\n  \"avant\": {\"version\": ");
  append_string(out, report.avant_version);
  out.append(", \"release_stage\": ");
  append_string(out, report.release_stage);
  out.append(", \"build\": ");
  append_string(out, report.build);
  out.append("},\n  \"generated_at\": ");
  append_string(out, report.generated_at_utc);
  out.append(",\n  \"host\": ");
  write_host(out, report.host, 1);
  out.append(",\n  \"backends\": ");
  write_backends(out, report.backends, 1);
  out.append(",\n  \"logical_devices\": ");
  write_logical_devices(out, report.logical_devices, 1);
  out.append(",\n  \"capabilities\": ");
  write_capabilities(out, report.capabilities, 1);
  out.append(",\n  \"boundaries\": ");
  append_string_array(out, report.boundaries, 1);
  out.append("\n}\n");
  return out;
}

std::string to_text(const Report& report) {
  std::string out;
  out.append("AvanT ").append(report.avant_version).append(" (").append(report.release_stage);
  out.append(")\nbuild      ").append(report.build);
  out.append("\ngenerated  ").append(report.generated_at_utc).append("\n");

  out.append("\nHOST\n");
  const auto& cpu = report.host.cpu;
  out.append("  cpu        ").append(cpu.model.empty() ? "unknown" : cpu.model);
  out.append(" (").append(std::to_string(cpu.physical_cores)).append(" physical / ");
  out.append(std::to_string(cpu.logical_cores)).append(" logical, ");
  out.append(std::to_string(cpu.numa_nodes)).append(" NUMA)\n");
  out.append("  isa        ");
  if (cpu.isa_features.empty()) {
    out.append("not reported\n");
  } else {
    for (std::size_t index = 0; index < cpu.isa_features.size(); ++index) {
      if (index != 0) {
        out.push_back(' ');
      }
      out.append(cpu.isa_features[index]);
    }
    out.push_back('\n');
  }
  out.append("  memory     ").append(human_bytes(report.host.memory.total_bytes));
  out.append(" total / ").append(human_bytes(report.host.memory.available_bytes));
  out.append(" available, page ").append(std::to_string(report.host.memory.page_size_bytes));
  out.append(" B, 2 MiB huge pages ").append(std::to_string(report.host.memory.hugepages_2m));
  out.push_back('\n');
  out.append("  discovery  ").append(to_string(report.host.discovery)).push_back('\n');
  if (!report.host.notes.empty()) {
    out.append("  notes      ").append(report.host.notes).push_back('\n');
  }

  out.append("\nBACKENDS\n");
  for (const auto& backend : report.backends) {
    out.append("  ").append(to_string(backend.backend));
    const std::size_t width = to_string(backend.backend).size();
    out.append(width < 11 ? 11 - width : 1, ' ');
    out.append(to_string(backend.availability));
    const std::size_t availability_width = to_string(backend.availability).size();
    out.append(availability_width < 12 ? 12 - availability_width : 1, ' ');
    out.append("discovery=").append(to_string(backend.discovery));
    out.append("  execution=").append(to_string(backend.execution));
    out.append("  devices=").append(std::to_string(backend.devices.size())).push_back('\n');
    if (!backend.detail.empty()) {
      out.append("             ").append(backend.detail).push_back('\n');
    }
    for (const auto& device : backend.devices) {
      out.append("             - ").append(device.name);
      out.append(" [").append(to_string(device.kind)).append("] ");
      out.append(human_bytes(device.memory_bytes));
      out.append(", max isolation ").append(to_string(device.max_isolation));
      if (!device.driver_version.empty()) {
        out.append(", driver ").append(device.driver_version);
      }
      out.push_back('\n');
    }
  }

  out.append("\nLOGICAL DEVICES\n");
  if (report.logical_devices.empty()) {
    out.append("  none (no execution backend in this milestone)\n");
  } else {
    for (const auto& device : report.logical_devices) {
      out.append("  ").append(device.name).append(" -> ");
      out.append(to_string(device.backend)).append(":");
      out.append(std::to_string(device.physical_index));
      out.append(", ").append(human_bytes(device.quota.memory_bytes));
      out.append(", isolation ").append(to_string(device.isolation)).push_back('\n');
    }
  }

  out.append("\nCAPABILITIES\n");
  for (const auto& capability : report.capabilities) {
    out.append("  ").append(to_string(capability.maturity));
    const std::size_t width = to_string(capability.maturity).size();
    out.append(width < 13 ? 13 - width : 1, ' ');
    out.append(capability.id).push_back('\n');
  }

  out.append("\nBOUNDARIES\n");
  for (const auto& boundary : report.boundaries) {
    out.append("  - ").append(boundary).push_back('\n');
  }
  return out;
}

}  // namespace avant
