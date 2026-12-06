// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <algorithm>
#include <sstream>
#include <string>
#include <string_view>

#include "avant/compute/operations.hpp"
#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/device/device.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

bool has_available_gpu(const std::vector<ArtificialDevice>& devices) {
  return std::any_of(devices.begin(), devices.end(),
                     [](const ArtificialDevice& device) {
                       return device.type == "gpu" && device.executable &&
                              device.state == DeviceState::available;
                     });
}

bool operation_supports_dtype(const OperationDescriptor& operation,
                              std::string_view dtype) {
  return compute::operation_supports_dtype(operation.id, dtype);
}

bool dtype_is_supported(const std::vector<std::string>& requested_operations,
                        std::string_view dtype) {
  for (const auto& id : requested_operations) {
    const OperationDescriptor* operation = find_operation(id);
    if (operation != nullptr && operation->status == "implemented" &&
        operation_supports_dtype(*operation, dtype)) {
      return true;
    }
  }
  return false;
}

void write_string_array(std::ostringstream& out,
                        const std::vector<std::string>& values,
                        std::string_view indent) {
  out << "[\n";
  for (std::size_t index = 0; index < values.size(); ++index) {
    out << indent << "  " << json::quote(values[index])
        << (index + 1 == values.size() ? "\n" : ",\n");
  }
  out << indent << "]";
}

void write_memory(std::ostringstream& out, const MemoryDomainDescriptor& memory,
                  std::string_view indent) {
  out << indent;
  out << "{\n";
  out << indent << "  \"id\": " << json::quote(memory.id) << ",\n";
  out << indent << "  \"domain\": " << json::quote(memory.domain) << ",\n";
  out << indent << "  \"provenance\": " << json::quote(memory.provenance)
      << ",\n";
  out << indent << "  \"available\": " << (memory.available ? "true" : "false")
      << ",\n";
  out << indent << "  \"local\": " << (memory.local ? "true" : "false")
      << ",\n";
  out << indent << "  \"total_bytes\": " << memory.total_bytes << ",\n";
  out << indent << "  \"available_bytes\": " << memory.available_bytes
      << ",\n";
  out << indent << "  \"declared_bytes\": " << memory.declared_bytes << ",\n";
  out << indent << "  \"allocator\": ";
  if (memory.allocator.empty()) {
    out << "null";
  } else {
    out << json::quote(memory.allocator);
  }
  out << ",\n";
  out << indent << "  \"device_id\": ";
  if (memory.device_id.empty()) {
    out << "null";
  } else {
    out << json::quote(memory.device_id);
  }
  out << ",\n";
  out << indent << "  \"detail\": " << json::quote(memory.detail) << "\n";
  out << indent << "}";
}

void write_device(std::ostringstream& out, const ArtificialDevice& device,
                  std::string_view indent) {
  out << indent;
  out << "{\n";
  out << indent << "  \"id\": " << json::quote(device.id) << ",\n";
  out << indent << "  \"type\": " << json::quote(device.type) << ",\n";
  out << indent << "  \"provenance\": " << json::quote(device.provenance)
      << ",\n";
  out << indent << "  \"state\": " << json::quote(device_state_name(device.state))
      << ",\n";
  out << indent << "  \"executable\": "
      << (device.executable ? "true" : "false") << ",\n";
  out << indent << "  \"backend\": ";
  if (device.backend.empty()) {
    out << "null";
  } else {
    out << json::quote(device.backend);
  }
  out << ",\n";
  out << indent << "  \"parent_id\": ";
  if (device.parent_id.empty()) {
    out << "null";
  } else {
    out << json::quote(device.parent_id);
  }
  out << ",\n";
  out << indent << "  \"profile_id\": ";
  if (device.profile_id.empty()) {
    out << "null";
  } else {
    out << json::quote(device.profile_id);
  }
  out << ",\n";
  out << indent << "  \"logical\": {\n";
  out << indent << "    \"units\": " << device.logical_units << ",\n";
  out << indent << "    \"unit\": " << json::quote(device.unit) << ",\n";
  out << indent << "    \"effective_units\": " << device.effective_units
      << ",\n";
  out << indent << "    \"declared_units\": " << device.declared_units << "\n";
  out << indent << "  },\n";
  out << indent << "  \"memory\": {\n";
  out << indent << "    \"total_bytes\": " << device.total_memory_bytes
      << ",\n";
  out << indent << "    \"available_bytes\": " << device.available_memory_bytes
      << ",\n";
  out << indent << "    \"domains\": ";
  write_string_array(out, device.memory_domains, std::string(indent) + "    ");
  out << "\n" << indent << "  },\n";
  out << indent << "  \"operations\": ";
  std::vector<std::string> operation_ids;
  operation_ids.reserve(device.operations.size());
  for (const auto& operation : device.operations) {
    operation_ids.push_back(operation.id);
  }
  write_string_array(out, operation_ids, std::string(indent) + "  ");
  out << ",\n";
  out << indent << "  \"detail\": " << json::quote(device.detail) << "\n";
  out << indent << "}";
}

}  // namespace

Result<HardwareBuildResult> build_hardware(
    const HardwareBuildRequest& request) {
  const HardwareProfile* profile =
      request.profile.has_value() ? &request.profile.value()
                                  : find_hardware_profile(request.profile_id);
  if (profile == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "unknown hardware profile '" + request.profile_id + "'");
  }
  const unsigned cpu_cores =
      request.cpu_cores.value_or(profile->requirements.cpu_cores);
  const std::uint64_t ram_bytes =
      request.ram_bytes.value_or(profile->requirements.ram_bytes);
  const unsigned gpu_count =
      request.gpu_count.value_or(profile->requirements.gpu_count);
  const std::uint64_t vram_bytes =
      request.vram_bytes.value_or(profile->requirements.vram_bytes);
  if (cpu_cores == 0) {
    return Status(StatusCode::invalid_argument,
                  "cpu_cores must be greater than zero");
  }
  if (ram_bytes == 0) {
    return Status(StatusCode::invalid_argument,
                  "ram_bytes must be greater than zero");
  }

  const std::vector<std::string> requested_operations =
      request.operations.empty() ? profile->requirements.operations
                                 : request.operations;
  const std::vector<std::string> requested_dtypes =
      request.dtypes.empty() ? profile->requirements.dtypes : request.dtypes;

  auto discovered = discover_devices();
  if (!discovered.ok()) {
    return discovered.status();
  }
  const DeviceReport& report = discovered.value();

  HardwareBuildResult result;
  result.schema = std::string(kBuildSchema);
  result.generated_at = utc_now_iso8601();
  result.profile_id = profile->id;
  result.profile_category = profile->category;
  result.devices = report.devices;
  result.memory_domains = report.memory_domains;
  result.warnings.push_back(
      "A build result is a configuration, not a reservation. It does not "
      "allocate memory or start an execution.");

  bool feasible = true;
  if (requested_operations.empty()) {
    feasible = false;
    result.reasons.push_back(
        "The profile does not request an executable operation.");
  }
  if (requested_dtypes.empty()) {
    feasible = false;
    result.reasons.push_back(
        "The profile does not request an executable dtype.");
  }
  if (profile->requirements.accelerator_required && gpu_count == 0) {
    feasible = false;
    result.reasons.push_back(
        "Profile '" + profile->id +
        "' requires an accelerator, but the request does not include a GPU.");
  }
  if (gpu_count > 0 && !has_available_gpu(report.devices)) {
    feasible = false;
    result.reasons.push_back(
        "Requested " + std::to_string(gpu_count) +
        " GPU(s), but no GPU backend is available in this build. AvanT does "
        "not substitute CPU execution for GPU acceleration.");
  }
  if (vram_bytes > 0) {
    feasible = false;
    result.reasons.push_back(
        "Requested device VRAM, but no device-memory allocator or GPU backend "
        "is implemented. Host RAM is never used as VRAM.");
  }
  if (profile->requirements.accelerator_required) {
    feasible = false;
    result.reasons.push_back(
        "Profile '" + profile->id +
        "' is accelerator-required and cannot be built until a real GPU "
        "backend is implemented.");
  }

  for (const auto& id : requested_operations) {
    const OperationDescriptor* operation = find_operation(id);
    if (operation == nullptr) {
      feasible = false;
      result.reasons.push_back("Operation '" + id +
                               "' is not registered in the operation registry.");
    } else if (operation->status != "implemented" ||
               operation->backend.empty()) {
      feasible = false;
      result.reasons.push_back(
          "Operation '" + id + "' is " + operation->status +
          ", not executable in this build.");
    }
  }
  for (const auto& dtype : requested_dtypes) {
    if (!dtype_is_supported(requested_operations, dtype)) {
      feasible = false;
      result.reasons.push_back(
          "No executable operation supports dtype '" + dtype +
          "'. The CPU tensor kernels support f32, f64, i64 and u64 "
          "operations.");
    }
  }
  const auto is_u64 = [](const std::string& dtype) {
    const auto parsed = compute::parse_dtype(dtype);
    return parsed.ok() && parsed.value() == compute::DType::u64;
  };
  const bool legacy_matmul_only =
      std::all_of(requested_operations.begin(), requested_operations.end(),
                  [](const std::string& id) { return id == "matmul"; }) &&
      std::all_of(requested_dtypes.begin(), requested_dtypes.end(), is_u64);
  const std::string selected_backend =
      legacy_matmul_only ? "cpu-matmul" : "cpu-kernel";

  const ArtificialDevice* cpu = nullptr;
  for (const auto& device : report.devices) {
    if (device.id == "cpu:0") {
      cpu = &device;
      break;
    }
  }
  if (cpu == nullptr || cpu->state != DeviceState::available ||
      !cpu->executable) {
    feasible = false;
    result.reasons.push_back(
        "The measured cpu:0 device is unavailable or not executable.");
  } else {
    if (static_cast<double>(cpu_cores) > cpu->effective_units) {
      feasible = false;
      result.reasons.push_back(
          "Requested " + std::to_string(cpu_cores) +
          " CPU core(s), but only " +
          std::to_string(cpu->effective_units) +
          " effective core(s) are measured for this process.");
    }
    const std::uint64_t available_memory =
        report.cpu.host_memory.effective_available_bytes;
    if (available_memory == 0 || ram_bytes > available_memory) {
      feasible = false;
      result.reasons.push_back(
          "Requested host memory exceeds the measured effective availability.");
    }
  }

  if (feasible) {
    for (auto& device : result.devices) {
      if (device.id == "cpu:0") {
        device.profile_id = profile->id;
        device.backend = selected_backend;
        device.state = DeviceState::configured;
        device.logical_units = static_cast<double>(cpu_cores);
        device.effective_units =
            std::min(static_cast<double>(cpu_cores), device.effective_units);
        device.limits.max_effective_units = device.effective_units;
        device.limits.max_memory_bytes = ram_bytes;
        device.detail =
            "Configured CPU device for profile '" + profile->id +
            "'. It executes through " + selected_backend +
            " and owns no additional physical capacity.";
      }
    }
    result.feasible = true;
    result.selected_device = "cpu:0";
    result.selected_backend = selected_backend;
    result.reasons.push_back(
        "Profile '" + profile->id +
        "' fits within measured effective CPU and host-memory capacity.");
    result.reasons.push_back(
        "CPU execution is explicit; no GPU or VRAM capacity is claimed.");
    if (profile->category == "inference") {
      result.warnings.push_back(
          "Inference is configured on the CPU reference backend. This is not "
          "GPU-accelerated inference.");
    }
    result.warnings.push_back(
        "The CPU device executes the implemented operation set through "
        "software kernels; it does not claim physical accelerator "
        "instructions.");
  } else {
    result.feasible = false;
  }
  return result;
}

std::string to_json(const HardwareBuildResult& result) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(result.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(result.generated_at) << ",\n";
  out << "  \"profile\": {\n";
  out << "    \"id\": " << json::quote(result.profile_id) << ",\n";
  out << "    \"category\": " << json::quote(result.profile_category) << "\n";
  out << "  },\n";
  out << "  \"feasible\": " << (result.feasible ? "true" : "false") << ",\n";
  out << "  \"selected_device\": ";
  if (result.selected_device.empty()) {
    out << "null";
  } else {
    out << json::quote(result.selected_device);
  }
  out << ",\n";
  out << "  \"selected_backend\": ";
  if (result.selected_backend.empty()) {
    out << "null";
  } else {
    out << json::quote(result.selected_backend);
  }
  out << ",\n";
  out << "  \"devices\": [\n";
  for (std::size_t index = 0; index < result.devices.size(); ++index) {
    write_device(out, result.devices[index], "    ");
    out << (index + 1 == result.devices.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"memory_domains\": [\n";
  for (std::size_t index = 0; index < result.memory_domains.size(); ++index) {
    write_memory(out, result.memory_domains[index], "    ");
    out << (index + 1 == result.memory_domains.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"reasons\": " << json::array(result.reasons) << ",\n";
  out << "  \"warnings\": " << json::array(result.warnings) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
