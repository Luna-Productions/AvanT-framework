// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/device/device.hpp"

#include <algorithm>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/fabric/fabric.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {


std::string device_id_for_pool(const ComputePool& pool) {
  if (pool.id == "cpu-ai") {
    return "cpu:0";
  }
  if (pool.id == "accelerator-ai") {
    return "gpu:0";
  }
  return pool.id;
}

std::string parent_device_id(const std::string& parent_id) {
  if (parent_id == "cpu-ai" || parent_id == "host-ai-memory") {
    return "cpu:0";
  }
  return parent_id;
}

std::string provenance_for(const ComputePool& pool) {
  if (pool.source == "simulated") {
    return "simulated";
  }
  if (pool.artificial) {
    return "logical";
  }
  return "physical";
}

std::string provenance_for(const MemoryPool& pool) {
  if (pool.source == "simulated") {
    return "simulated";
  }
  if (pool.artificial) {
    return "logical";
  }
  return "physical";
}

std::vector<DeviceOperation> executable_operations() {
  std::vector<DeviceOperation> result;
  for (const auto& operation : operations()) {
    if (operation.status == "implemented" && !operation.backend.empty()) {
      result.push_back(operation);
    }
  }
  return result;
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

void write_operation(std::ostringstream& out, const DeviceOperation& operation,
                     std::string_view indent) {
  out << indent;
  out << "{\n";
  out << indent << "  \"id\": " << json::quote(operation.id) << ",\n";
  out << indent << "  \"category\": " << json::quote(operation.category)
      << ",\n";
  out << indent << "  \"status\": " << json::quote(operation.status) << ",\n";
  out << indent << "  \"backend\": ";
  if (operation.backend.empty()) {
    out << "null";
  } else {
    out << json::quote(operation.backend);
  }
  out << ",\n";
  out << indent << "  \"dtypes\": ";
  write_strings(out, operation.dtypes, std::string(indent) + "  ");
  out << ",\n";
  out << indent << "  \"detail\": " << json::quote(operation.detail) << "\n";
  out << indent << "}";
}

void write_mapping(std::ostringstream& out, const ResourceMapping& mapping,
                   std::string_view indent) {
  out << indent;
  out << "{\n";
  out << indent << "  \"resource\": " << json::quote(mapping.resource) << ",\n";
  out << indent << "  \"domain\": " << json::quote(mapping.domain) << ",\n";
  out << indent << "  \"provenance\": " << json::quote(mapping.provenance)
      << ",\n";
  out << indent << "  \"source\": " << json::quote(mapping.source) << ",\n";
  out << indent << "  \"units\": " << mapping.units << ",\n";
  out << indent << "  \"bytes\": " << mapping.bytes << "\n";
  out << indent << "}";
}

void write_device(std::ostringstream& out, const ArtificialDevice& device,
                  std::string_view indent) {
  out << indent;
  out << "{\n";
  out << indent << "  \"id\": " << json::quote(device.id) << ",\n";
  out << indent << "  \"type\": " << json::quote(device.type) << ",\n";
  out << indent << "  \"architecture\": " << json::quote(device.architecture)
      << ",\n";
  out << indent << "  \"backend\": ";
  if (device.backend.empty()) {
    out << "null";
  } else {
    out << json::quote(device.backend);
  }
  out << ",\n";
  out << indent << "  \"provenance\": " << json::quote(device.provenance)
      << ",\n";
  out << indent << "  \"state\": " << json::quote(device_state_name(device.state))
      << ",\n";
  out << indent << "  \"executable\": "
      << (device.executable ? "true" : "false") << ",\n";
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
  write_strings(out, device.memory_domains, std::string(indent) + "    ");
  out << "\n" << indent << "  },\n";
  out << indent << "  \"mappings\": [\n";
  for (std::size_t index = 0; index < device.mappings.size(); ++index) {
    write_mapping(out, device.mappings[index], std::string(indent) + "    ");
    out << (index + 1 == device.mappings.size() ? "\n" : ",\n");
  }
  out << indent << "  ],\n";
  out << indent << "  \"operations\": [\n";
  for (std::size_t index = 0; index < device.operations.size(); ++index) {
    write_operation(out, device.operations[index], std::string(indent) + "    ");
    out << (index + 1 == device.operations.size() ? "\n" : ",\n");
  }
  out << indent << "  ],\n";
  out << indent << "  \"limits\": {\n";
  out << indent << "    \"max_effective_units\": "
      << device.limits.max_effective_units << ",\n";
  out << indent << "    \"max_memory_bytes\": "
      << device.limits.max_memory_bytes << ",\n";
  out << indent << "    \"scope\": " << json::quote(device.limits.scope)
      << "\n";
  out << indent << "  },\n";
  out << indent << "  \"telemetry\": {\n";
  out << indent << "    \"measured\": "
      << (device.telemetry.measured ? "true" : "false") << ",\n";
  out << indent << "    \"detail\": " << json::quote(device.telemetry.detail)
      << "\n";
  out << indent << "  },\n";
  out << indent << "  \"detail\": " << json::quote(device.detail) << ",\n";
  out << indent << "  \"limitations\": ";
  write_strings(out, device.limitations, std::string(indent) + "  ");
  out << "\n" << indent << "}";
}

void write_memory_domain(std::ostringstream& out,
                         const MemoryDomainDescriptor& memory,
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

void write_backend(std::ostringstream& out, const BackendDescriptor& backend,
                   std::string_view indent) {
  out << indent;
  out << "{\n";
  out << indent << "  \"id\": " << json::quote(backend.id) << ",\n";
  out << indent << "  \"status\": " << json::quote(backend.status) << ",\n";
  out << indent << "  \"available\": "
      << (backend.available ? "true" : "false") << ",\n";
  out << indent << "  \"operations\": ";
  write_strings(out, backend.operations, std::string(indent) + "  ");
  out << ",\n";
  out << indent << "  \"memory_domains\": ";
  write_strings(out, backend.memory_domains, std::string(indent) + "  ");
  out << ",\n";
  out << indent << "  \"detail\": " << json::quote(backend.detail) << "\n";
  out << indent << "}";
}

}  // namespace

const char* device_state_name(DeviceState state) noexcept {
  switch (state) {
    case DeviceState::defined:
      return "defined";
    case DeviceState::configured:
      return "configured";
    case DeviceState::available:
      return "available";
    case DeviceState::reserved:
      return "reserved";
    case DeviceState::busy:
      return "busy";
    case DeviceState::unavailable:
      return "unavailable";
    case DeviceState::failed:
      return "failed";
    case DeviceState::retired:
      return "retired";
  }
  return "unknown";
}

Result<DeviceReport> discover_devices() {
  auto fabric = discover_fabric();
  if (!fabric.ok()) {
    return fabric.status();
  }
  return discover_devices(fabric.value());
}

Result<DeviceReport> discover_devices(const FabricReport& source) {
  DeviceReport report;
  report.schema = std::string(kDeviceSchema);
  report.generated_at = utc_now_iso8601();
  report.os = source.os;
  report.architecture = source.architecture;
  report.cpu = source.cpu;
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
  report.operations = operations();

  const auto executable = executable_operations();
  for (const auto& pool : source.compute_pools) {
    ArtificialDevice device;
    device.id = device_id_for_pool(pool);
    device.type = pool.unit == "accelerator" ? "gpu" : "cpu";
    device.architecture = report.architecture;
    device.backend = pool.backend;
    device.provenance = provenance_for(pool);
    device.state =
        pool.available ? DeviceState::available : DeviceState::unavailable;
    device.executable = pool.available && device.type == "cpu" &&
                        !pool.backend.empty();
    device.parent_id = parent_device_id(pool.parent_id);
    device.logical_units = static_cast<double>(pool.total_units);
    device.unit = pool.unit;
    device.effective_units = pool.effective_units;
    device.declared_units = pool.declared_units;
    device.detail = pool.detail;
    if (device.type == "cpu") {
      device.memory_domains = {"host_ram"};
      device.operations = executable;
      device.limits.max_effective_units = pool.effective_units;
      if (pool.id == "cpu-ai") {
        device.total_memory_bytes =
            report.cpu.host_memory.effective_total_bytes;
        device.available_memory_bytes =
            report.cpu.host_memory.effective_available_bytes;
        device.limits.max_memory_bytes =
            report.cpu.host_memory.effective_available_bytes;
      } else {
        device.detail +=
            " Memory is supplied by a separate host-memory pool; no capacity "
            "is attached to this CPU slice.";
      }
      device.limitations = {
          "Logical CPU view over measured worker-thread capacity.",
          "Operations execute through CPU kernel backends; no synthetic or "
          "GPU instruction path is implied.",
      };
    } else {
      device.memory_domains = {"pinned_host", "device_memory", "unified_memory",
                               "peer_memory"};
      device.operations = {};
      device.limitations = {
          "No GPU backend or device-memory allocator is implemented.",
          "Declared units are a shape for planning, not physical GPU "
          "capacity.",
      };
    }
    device.telemetry = {
        false,
        "Execution reports carry measured wall/CPU time. No live device "
        "telemetry stream is implemented."};
    device.mappings.push_back(
        {.resource = device.type == "cpu" ? "cpu" : "accelerator",
         .domain = device.type == "cpu" ? "cpu" : "accelerator",
         .provenance = device.provenance,
         .source = pool.capacity_source,
         .units = device.logical_units,
         .bytes = 0});
    report.devices.push_back(std::move(device));
  }

  for (const auto& pool : source.memory_pools) {
    MemoryDomainDescriptor memory;
    memory.id = pool.id;
    memory.domain = pool.domain;
    memory.provenance =
        pool.source == "simulated"
            ? "simulated"
            : (pool.available ? provenance_for(pool) : "none");
    memory.available = pool.available;
    memory.local = pool.domain != "peer_memory";
    memory.total_bytes = pool.total_bytes;
    memory.available_bytes = pool.available_bytes;
    memory.declared_bytes = pool.declared_bytes;
    memory.allocator =
        pool.domain == "host_ram" ? "HostMemoryEngine" : "none";
    memory.device_id = pool.domain == "host_ram" ? "cpu:0" : "gpu:0";
    memory.detail = pool.detail;
    report.memory_domains.push_back(std::move(memory));
  }
  report.memory_domains.push_back(
      {.id = "remote-memory",
       .domain = "remote_memory",
       .provenance = "none",
       .available = false,
       .local = false,
       .total_bytes = 0,
       .available_bytes = 0,
       .declared_bytes = 0,
       .allocator = "none",
       .device_id = "",
       .detail =
           "Remote memory is a contract boundary only. No distributed "
           "transport, address space or failure model is implemented."});

  std::vector<std::string> kernel_operations;
  for (const auto& operation : executable) {
    kernel_operations.push_back(operation.id);
  }
  report.backends = {
      {.id = "cpu",
       .status = "available",
       .available = true,
       .operations = {"matmul"},
       .memory_domains = {"host_ram"},
       .detail =
           "Host CPU discovery and the legacy cpu-matmul execution backend "
           "are available."},
      {.id = "cpu-kernel",
       .status = "available",
       .available = true,
       .operations = kernel_operations,
       .memory_domains = {"host_ram", "tensor_memory", "shared_memory",
                          "unified_memory"},
       .detail =
           "Host CPU tensor kernels for implemented operations. Execution is "
           "software on a CPU, not GPU acceleration."},
      {.id = "gpu",
       .status = "unavailable",
       .available = false,
       .operations = {},
       .memory_domains = {},
       .detail =
           "Physical display controllers may be discovered, but no GPU "
           "execution or device-memory allocation backend is compiled in this "
           "build. No GPU work can be scheduled."},
      {.id = "remote",
       .status = "unavailable",
       .available = false,
       .operations = {},
       .memory_domains = {"remote_memory"},
       .detail =
           "No distributed transport, synchronization or failure model is "
           "implemented."},
  };

  report.limitations = {
      "Artificial devices are logical views over measured physical capacity; "
      "they do not add CPUs, GPUs, RAM or VRAM.",
      "CPU tensor kernels implement matrix, element-wise, activation, "
      "reduction, normalization, transform and attention operations. No "
      "physical accelerator kernel is implemented.",
      "The artificial GPU device is present with zero capacity and "
      "executable=false until a real backend can execute work. A discovered "
      "physical GPU is reported separately and is not a software GPU.",
      "Simulated pools remain unavailable and cannot satisfy physical "
      "requests.",
      "Telemetry is execution-scoped; no live utilization feed is implemented.",
  };
  return report;
}

std::string to_json(const DeviceReport& report) {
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
  out << "    \"effective_cpu_cores\": " << report.cpu.effective_cores
      << ",\n";
  out << "    \"cpu_limit_source\": "
      << json::quote(report.cpu.cpu_limit_source) << ",\n";
  out << "    \"features\": " << json::array(report.cpu.features) << ",\n";
  out << "    \"feature_source\": "
      << json::quote(report.cpu.feature_source) << ",\n";
  out << "    \"host_memory\": {\n";
  out << "      \"total_bytes\": " << memory.effective_total_bytes << ",\n";
  out << "      \"available_bytes\": " << memory.effective_available_bytes
      << "\n";
  out << "    }\n";
  out << "  },\n";
  out << "  \"gpus\": " << to_json(report.gpus) << ",\n";
  out << "  \"devices\": [\n";
  for (std::size_t index = 0; index < report.devices.size(); ++index) {
    write_device(out, report.devices[index], "    ");
    out << (index + 1 == report.devices.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"memory_domains\": [\n";
  for (std::size_t index = 0; index < report.memory_domains.size(); ++index) {
    write_memory_domain(out, report.memory_domains[index], "    ");
    out << (index + 1 == report.memory_domains.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"backends\": [\n";
  for (std::size_t index = 0; index < report.backends.size(); ++index) {
    write_backend(out, report.backends[index], "    ");
    out << (index + 1 == report.backends.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"operations\": [\n";
  for (std::size_t index = 0; index < report.operations.size(); ++index) {
    write_operation(out, report.operations[index], "    ");
    out << (index + 1 == report.operations.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"limitations\": " << json::array(report.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
