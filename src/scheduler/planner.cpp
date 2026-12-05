// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/scheduler/planner.hpp"

#include <sstream>
#include <string>
#include <string_view>

#include "avant/version.hpp"

namespace avant {
namespace {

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
        escaped << static_cast<char>(character);
        break;
    }
  }
  return escaped.str();
}

std::string quoted(std::string_view value) {
  return "\"" + escape_json(value) + "\"";
}

void write_string_array(std::ostringstream& out,
                        const std::vector<std::string>& values) {
  out << "[";
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (index != 0) {
      out << ", ";
    }
    out << quoted(values[index]);
  }
  out << "]";
}

}  // namespace

Result<PlanDecision> plan(const ResourceRequest& request, const CpuInfo& cpu) {
  if (request.cpu_cores == 0) {
    return Status(StatusCode::invalid_argument,
                  "cpu_cores must be greater than zero");
  }
  if (request.ram_bytes == 0) {
    return Status(StatusCode::invalid_argument,
                  "ram_bytes must be greater than zero");
  }

  PlanDecision decision;
  bool feasible = true;
  decision.warnings.push_back(
      "Feasibility is evaluated against a snapshot of host availability; no "
      "reservation is created.");

  if (request.workload != "cpu-matmul") {
    feasible = false;
    decision.reasons.push_back(
        "Workload '" + request.workload +
        "' is not implemented; supported workloads: cpu-matmul.");
  }

  if (request.framework != "native-cli") {
    feasible = false;
    decision.reasons.push_back(
        "Framework '" + request.framework +
        "' has no adapter; supported frameworks: native-cli.");
  }

  if (request.gpu_count > 0 || request.vram_bytes > 0) {
    feasible = false;
    decision.reasons.push_back(
        "GPU execution is not implemented in this build. AvanT does not claim "
        "GPU or VRAM capacity that it cannot measure.");
  }

  if (!feasible) {
    decision.feasible = false;
    return decision;
  }

  if (cpu.host_memory.available_bytes == 0) {
    feasible = false;
    decision.reasons.push_back(
        "Host memory availability is unknown, so the request cannot be "
        "validated.");
    return decision;
  }

  if (request.cpu_cores > cpu.logical_cores) {
    feasible = false;
    decision.reasons.push_back(
        "Requested CPU cores exceed the measured logical core count.");
  }

  if (request.ram_bytes > cpu.host_memory.available_bytes) {
    feasible = false;
    decision.reasons.push_back(
        "Requested RAM exceeds the measured available host memory.");
  }

  if (!feasible) {
    decision.feasible = false;
    return decision;
  }

  decision.feasible = true;
  decision.selected_device = "cpu:0";
  decision.selected_backend = "cpu-matmul";
  decision.reasons.push_back(
      "Request fits within measured host CPU and available host RAM.");
  return decision;
}

std::string to_json(const ResourceRequest& request,
                    const PlanDecision& decision) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << quoted(kPlanSchema) << ",\n";
  out << "  \"request\": {\n";
  out << "    \"workload\": " << quoted(request.workload) << ",\n";
  out << "    \"framework\": " << quoted(request.framework) << ",\n";
  out << "    \"cpu_cores\": " << request.cpu_cores << ",\n";
  out << "    \"ram_bytes\": " << request.ram_bytes << ",\n";
  out << "    \"gpu_count\": " << request.gpu_count << ",\n";
  out << "    \"vram_bytes\": " << request.vram_bytes << "\n";
  out << "  },\n";
  out << "  \"feasible\": " << (decision.feasible ? "true" : "false") << ",\n";
  out << "  \"selected_device\": ";
  if (decision.selected_device.empty()) {
    out << "null";
  } else {
    out << quoted(decision.selected_device);
  }
  out << ",\n";
  out << "  \"selected_backend\": ";
  if (decision.selected_backend.empty()) {
    out << "null";
  } else {
    out << quoted(decision.selected_backend);
  }
  out << ",\n";
  out << "  \"reasons\": ";
  write_string_array(out, decision.reasons);
  out << ",\n";
  out << "  \"warnings\": ";
  write_string_array(out, decision.warnings);
  out << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
