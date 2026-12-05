// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/scheduler/planner.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <string_view>

#include "avant/core/json.hpp"
#include "avant/scheduler/registry.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

constexpr double kEpsilon = 1e-9;

std::string supported_workloads() {
  std::string result;
  for (const auto& workload : workloads()) {
    if (!result.empty()) {
      result += ", ";
    }
    result += workload.id;
  }
  return result;
}

std::string supported_frameworks() {
  std::string result;
  for (const auto& adapter : framework_adapters()) {
    if (adapter.status != "implemented") {
      continue;
    }
    if (!result.empty()) {
      result += ", ";
    }
    result += adapter.id;
  }
  return result;
}

double effective_cpu_cores(const CpuInfo& cpu) {
  return cpu.effective_cores > 0.0 || cpu.cpu_quota_limited
             ? cpu.effective_cores
             : static_cast<double>(cpu.logical_cores);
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
      "Feasibility is evaluated against a snapshot of measured host and "
      "effective process/container capacity; no reservation is created.");

  const OperationDescriptor* operation = find_operation(request.operation);
  if (operation == nullptr) {
    feasible = false;
    decision.reasons.push_back(
        "Operation '" + request.operation +
        "' is not registered; only implemented operations can be scheduled.");
  } else if (operation->status != "implemented" ||
             operation->backend.empty()) {
    feasible = false;
    decision.reasons.push_back(
        "Operation '" + request.operation + "' is " + operation->status +
        ", not executable in this build.");
  }

  const WorkloadDescriptor* workload = find_workload(request.workload);
  if (workload == nullptr) {
    feasible = false;
    decision.reasons.push_back(
        "Workload '" + request.workload +
        "' is not registered; supported workloads: " + supported_workloads() +
        ".");
  }

  const FrameworkAdapterDescriptor* adapter =
      find_framework_adapter(request.framework);
  if (adapter == nullptr) {
    feasible = false;
    decision.reasons.push_back(
        "Framework '" + request.framework +
        "' has no registered adapter; supported frameworks: " +
        supported_frameworks() + ".");
  } else if (adapter->status != "implemented") {
    feasible = false;
    decision.reasons.push_back(
        "Framework '" + request.framework + "' is " + adapter->status +
        ", not implemented.");
  } else if (workload != nullptr &&
             !workload_supports_framework(request.workload,
                                          request.framework)) {
    feasible = false;
    decision.reasons.push_back(
        "Workload '" + request.workload + "' does not support framework '" +
        request.framework + "'.");
  }

  if (workload != nullptr && operation != nullptr &&
      std::find(workload->operations.begin(), workload->operations.end(),
                request.operation) == workload->operations.end()) {
    feasible = false;
    decision.reasons.push_back(
        "Workload '" + request.workload + "' does not declare operation '" +
        request.operation + "'.");
  }

  if (workload != nullptr && workload->memory_domain != "host_ram") {
    feasible = false;
    decision.reasons.push_back(
        "Workload '" + request.workload + "' requires memory domain '" +
        workload->memory_domain +
        "', which has no implemented allocator in this build.");
  }

  if (request.gpu_count > 0 || request.vram_bytes > 0) {
    feasible = false;
    decision.reasons.push_back(
        "GPU execution is not implemented in this build. AvanT does not claim "
        "GPU or VRAM capacity that it cannot measure.");
  }

  const double effective_cores = effective_cpu_cores(cpu);
  const std::uint64_t effective_ram =
      cpu.host_memory.available_known
          ? cpu.host_memory.effective_available_bytes
          : 0;
  decision.effective_cpu_cores =
      std::isfinite(effective_cores) ? effective_cores : 0.0;
  decision.effective_ram_bytes = effective_ram;
  decision.capacity_source = cpu.cpu_limit_source;
  if (!cpu.host_memory.limit_source.empty()) {
    if (!decision.capacity_source.empty()) {
      decision.capacity_source += "; ";
    }
    decision.capacity_source += cpu.host_memory.limit_source;
  }

  if (!feasible) {
    decision.feasible = false;
    return decision;
  }

  if (!std::isfinite(effective_cores) || effective_cores <= 0.0) {
    feasible = false;
    decision.reasons.push_back(
        "Effective CPU capacity is unknown or zero, so the request cannot "
        "be validated.");
  } else if (static_cast<double>(request.cpu_cores) >
             effective_cores + kEpsilon) {
    feasible = false;
    decision.reasons.push_back(
        "Requested " + std::to_string(request.cpu_cores) +
        " CPU core(s), but only " + std::to_string(effective_cores) +
        " core(s) are effective for this process.");
  }

  if (effective_ram == 0) {
    feasible = false;
    decision.reasons.push_back(
        "Effective memory availability is unknown or zero, so the request "
        "cannot be validated.");
  } else if (request.ram_bytes > effective_ram) {
    feasible = false;
    decision.reasons.push_back(
        "Requested RAM exceeds the effective available memory for this "
        "process.");
  }

  if (!feasible) {
    decision.feasible = false;
    return decision;
  }

  decision.feasible = true;
  decision.selected_device = "cpu:0";
  decision.selected_backend = workload->backend;
  decision.reasons.push_back(
      "Request fits within effective process/container CPU and memory "
      "capacity.");
  return decision;
}

std::string to_json(const ResourceRequest& request,
                    const PlanDecision& decision) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(kPlanSchema) << ",\n";
  out << "  \"request\": {\n";
  out << "    \"workload\": " << json::quote(request.workload) << ",\n";
  out << "    \"operation\": " << json::quote(request.operation) << ",\n";
  out << "    \"framework\": " << json::quote(request.framework) << ",\n";
  out << "    \"cpu_cores\": " << request.cpu_cores << ",\n";
  out << "    \"ram_bytes\": " << request.ram_bytes << ",\n";
  out << "    \"gpu_count\": " << request.gpu_count << ",\n";
  out << "    \"vram_bytes\": " << request.vram_bytes << "\n";
  out << "  },\n";
  out << "  \"capacity\": {\n";
  out << "    \"effective_cpu_cores\": " << decision.effective_cpu_cores
      << ",\n";
  out << "    \"effective_ram_bytes\": " << decision.effective_ram_bytes
      << ",\n";
  out << "    \"source\": " << json::quote(decision.capacity_source) << "\n";
  out << "  },\n";
  out << "  \"feasible\": " << (decision.feasible ? "true" : "false") << ",\n";
  out << "  \"selected_device\": ";
  if (decision.selected_device.empty()) {
    out << "null";
  } else {
    out << json::quote(decision.selected_device);
  }
  out << ",\n";
  out << "  \"selected_backend\": ";
  if (decision.selected_backend.empty()) {
    out << "null";
  } else {
    out << json::quote(decision.selected_backend);
  }
  out << ",\n";
  out << "  \"reasons\": " << json::array(decision.reasons) << ",\n";
  out << "  \"warnings\": " << json::array(decision.warnings) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
