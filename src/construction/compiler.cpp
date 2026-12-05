// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/construction/construction.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

bool contains(const std::vector<std::string>& values, std::string_view value) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

bool is_host_domain(std::string_view domain) { return domain == "host_ram"; }

std::string unit_backend(ProcessingUnitKind kind, std::string_view operation,
                         std::string_view dtype,
                         std::string_view execution) {
  if (execution != "auto" && execution != "cpu-matmul") {
    return {};
  }
  if (operation != "matmul" || dtype != "uint64") {
    return {};
  }
  if (kind == ProcessingUnitKind::general || kind == ProcessingUnitKind::matrix ||
      kind == ProcessingUnitKind::tensor) {
    return "cpu-matmul";
  }
  return {};
}

const CompiledMemorySpace* find_memory_space(const CompiledDevice& device,
                                             std::string_view id) {
  for (const auto& space : device.memory_spaces) {
    if (space.id == id) {
      return &space;
    }
  }
  return nullptr;
}

const CompiledProcessingUnit* find_processing_unit(const CompiledDevice& device,
                                                   std::string_view id) {
  for (const auto& unit : device.processing_units) {
    if (unit.id == id) {
      return &unit;
    }
  }
  return nullptr;
}

bool has_supported_link_to_host_memory(const CompiledDevice& device,
                                       std::string_view unit_id) {
  for (const auto& link : device.interconnects) {
    if (!link.supported) {
      continue;
    }
    const CompiledMemorySpace* memory = nullptr;
    if (link.from == unit_id) {
      memory = find_memory_space(device, link.to);
    } else if (link.to == unit_id) {
      memory = find_memory_space(device, link.from);
    }
    if (memory != nullptr && memory->available &&
        is_host_domain(memory->domain)) {
      return true;
    }
  }
  return false;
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

void write_unit(std::ostringstream& out, const CompiledProcessingUnit& unit,
                std::string_view indent) {
  out << indent << "{\n";
  out << indent << "  \"id\": " << json::quote(unit.id) << ",\n";
  out << indent << "  \"kind\": "
      << json::quote(processing_unit_kind_name(unit.kind)) << ",\n";
  out << indent << "  \"count\": " << unit.count << ",\n";
  out << indent << "  \"threads\": " << unit.threads << ",\n";
  out << indent << "  \"operations\": ";
  write_strings(out, unit.operations, std::string(indent) + "  ");
  out << ",\n";
  out << indent << "  \"dtypes\": ";
  write_strings(out, unit.dtypes, std::string(indent) + "  ");
  out << ",\n";
  out << indent << "  \"backend\": ";
  if (unit.backend.empty()) {
    out << "null";
  } else {
    out << json::quote(unit.backend);
  }
  out << ",\n";
  out << indent << "  \"executable\": "
      << (unit.executable ? "true" : "false") << ",\n";
  out << indent << "  \"reasons\": ";
  write_strings(out, unit.reasons, std::string(indent) + "  ");
  out << ",\n";
  out << indent << "  \"detail\": " << json::quote(unit.detail) << "\n";
  out << indent << "}";
}

void write_memory(std::ostringstream& out, const CompiledMemorySpace& memory,
                  std::string_view indent) {
  out << indent << "{\n";
  out << indent << "  \"id\": " << json::quote(memory.id) << ",\n";
  out << indent << "  \"domain\": " << json::quote(memory.domain) << ",\n";
  out << indent << "  \"bytes\": " << memory.bytes << ",\n";
  out << indent << "  \"alignment\": " << memory.alignment << ",\n";
  out << indent << "  \"local\": " << (memory.local ? "true" : "false")
      << ",\n";
  out << indent << "  \"owner\": " << json::quote(memory.owner) << ",\n";
  out << indent << "  \"available\": "
      << (memory.available ? "true" : "false") << ",\n";
  out << indent << "  \"allocator\": ";
  if (memory.allocator.empty()) {
    out << "null";
  } else {
    out << json::quote(memory.allocator);
  }
  out << ",\n";
  out << indent << "  \"detail\": " << json::quote(memory.detail) << "\n";
  out << indent << "}";
}

void write_interconnect(std::ostringstream& out,
                        const CompiledInterconnect& link,
                        std::string_view indent) {
  out << indent << "{\n";
  out << indent << "  \"id\": " << json::quote(link.id) << ",\n";
  out << indent << "  \"from\": " << json::quote(link.from) << ",\n";
  out << indent << "  \"to\": " << json::quote(link.to) << ",\n";
  out << indent << "  \"mechanism\": " << json::quote(link.mechanism)
      << ",\n";
  out << indent << "  \"synchronization\": "
      << json::quote(link.synchronization) << ",\n";
  out << indent << "  \"local\": " << (link.local ? "true" : "false")
      << ",\n";
  out << indent << "  \"bandwidth_bytes_per_second\": "
      << link.bandwidth_bytes_per_second << ",\n";
  out << indent << "  \"latency_ns\": " << link.latency_ns << ",\n";
  out << indent << "  \"measured\": " << (link.measured ? "true" : "false")
      << ",\n";
  out << indent << "  \"supported\": "
      << (link.supported ? "true" : "false") << ",\n";
  out << indent << "  \"detail\": " << json::quote(link.detail) << "\n";
  out << indent << "}";
}

void write_queue(std::ostringstream& out, const CompiledQueue& queue,
                 std::string_view indent) {
  out << indent << "{\n";
  out << indent << "  \"id\": " << json::quote(queue.id) << ",\n";
  out << indent << "  \"depth\": " << queue.depth << ",\n";
  out << indent << "  \"policy\": " << json::quote(queue.policy) << ",\n";
  out << indent << "  \"available\": "
      << (queue.available ? "true" : "false") << ",\n";
  out << indent << "  \"detail\": " << json::quote(queue.detail) << "\n";
  out << indent << "}";
}

}  // namespace

Result<CompiledDevice> compile_architecture(const ArchitectureSpec& spec) {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }

  CompiledDevice device;
  device.schema = std::string(kCompiledSchema);
  device.generated_at = utc_now_iso8601();
  device.id = spec.id;
  device.kind = spec.kind;
  device.provenance = spec.provenance;
  device.workload = spec.workload;
  device.backend = spec.backend_id;
  device.scheduling_policy = spec.scheduling_policy;
  device.isolation = spec.isolation;
  device.execution_class = "cpu";
  device.executor = "cpu-runtime";

  bool executable = true;
  const auto reject = [&device, &executable](std::string reason) {
    executable = false;
    device.reasons.push_back(std::move(reason));
  };

  if (spec.provenance != "physical" && spec.provenance != "logical" &&
      spec.provenance != "software" && spec.provenance != "simulated") {
    reject("Unknown provenance '" + spec.provenance + "'.");
  }

  if (spec.kind == "gpu") {
    if (spec.provenance == "software") {
      device.kind = "software_gpu";
      device.software_emulation = true;
    } else {
      reject(
          "Physical GPU construction is not implemented. Use kind "
          "'software_gpu' with provenance 'software' for CPU-backed "
          "software execution.");
      device.execution_class = "none";
      device.executor = "unavailable";
    }
  } else if (spec.kind == "software_gpu") {
    device.kind = "software_gpu";
    device.software_emulation = true;
    if (spec.provenance != "software") {
      reject(
          "software_gpu requires provenance 'software'; it must not be "
          "reported as physical GPU capacity.");
    }
  } else {
    device.kind = "cpu";
  }

  const auto backend = find_backend(spec.backend_id);
  if (!backend.has_value()) {
    reject("Backend '" + spec.backend_id +
           "' is not a known execution backend.");
  } else {
    device.backend = backend->id;
    if (!backend->available) {
      reject("Backend '" + spec.backend_id + "' is unavailable: " +
             backend->detail);
    }
  }

  std::uint64_t total_threads = 0;
  bool any_executable_unit = false;
  for (const auto& spec_unit : spec.processing_units) {
    CompiledProcessingUnit unit;
    unit.id = spec_unit.id;
    unit.kind = spec_unit.kind;
    unit.count = spec_unit.count;
    unit.threads = spec_unit.threads;
    unit.operations = spec_unit.operations;
    unit.dtypes = spec_unit.dtypes;

    bool unit_ok = true;
    for (const auto& operation_id : spec_unit.operations) {
      const OperationDescriptor* operation = find_operation(operation_id);
      if (operation == nullptr) {
        unit_ok = false;
        unit.reasons.push_back("Operation '" + operation_id +
                               "' is not registered.");
        continue;
      }
      if (operation->status != "implemented" || operation->backend.empty()) {
        unit_ok = false;
        unit.reasons.push_back("Operation '" + operation_id + "' is " +
                               operation->status + ", not executable.");
      }
      for (const auto& dtype : spec_unit.dtypes) {
        if (!contains(operation->dtypes, dtype)) {
          unit_ok = false;
          unit.reasons.push_back("Operation '" + operation_id +
                                 "' does not support dtype '" + dtype + "'.");
          continue;
        }
        const std::string selected =
            unit_backend(spec_unit.kind, operation_id, dtype,
                         spec_unit.execution);
        if (selected.empty()) {
          unit_ok = false;
          unit.reasons.push_back(
              "Processing unit kind '" +
              std::string(processing_unit_kind_name(spec_unit.kind)) +
              "' has no backend for operation '" + operation_id +
              "' with dtype '" + dtype + "'.");
        } else {
          unit.backend = selected;
        }
      }
    }
    if (spec_unit.execution != "auto" && spec_unit.execution != "cpu-matmul") {
      unit_ok = false;
      unit.reasons.push_back("Requested execution mapping '" +
                             spec_unit.execution +
                             "' is not implemented.");
    }
    if (unit_ok && unit.backend.empty()) {
      unit_ok = false;
      unit.reasons.push_back(
          "No implemented backend maps this processing unit.");
    }
    unit.executable = unit_ok;
    if (unit_ok) {
      any_executable_unit = true;
      unit.detail =
          "Executable software processing unit backed by " + unit.backend +
          "; it does not create additional physical cores.";
    } else {
      unit.detail =
          "Processing unit is retained as an unsupported structural "
          "component and is not executable.";
      reject("Processing unit '" + unit.id + "' is not executable.");
    }

    if (spec_unit.count >
        std::numeric_limits<std::uint64_t>::max() / spec_unit.threads) {
      reject("Processing unit '" + unit.id +
             "' thread count overflows the supported range.");
    } else {
      const std::uint64_t unit_threads =
          static_cast<std::uint64_t>(spec_unit.count) * spec_unit.threads;
      if (unit_threads >
          std::numeric_limits<std::uint64_t>::max() - total_threads) {
        reject("Total worker-thread count overflows the supported range.");
      } else {
        total_threads += unit_threads;
      }
    }
    device.processing_units.push_back(std::move(unit));
  }
  if (!any_executable_unit) {
    reject("No processing unit is executable in this build.");
  }

  if (total_threads == 0) {
    reject("The architecture requests no worker threads.");
  } else if (total_threads > std::numeric_limits<unsigned>::max()) {
    reject("Total worker-thread count is too large.");
  } else {
    device.worker_threads = static_cast<unsigned>(total_threads);
  }
  const double effective_cores =
      std::max(1.0, std::floor(cpu.value().effective_cores));
  if (cpu.value().effective_cores <= 0.0) {
    reject("Measured effective CPU capacity is zero or unknown.");
  } else if (static_cast<double>(device.worker_threads) > effective_cores) {
    reject("Requested " + std::to_string(device.worker_threads) +
           " worker thread(s), but only " +
           std::to_string(effective_cores) +
           " effective CPU core(s) are measured. Logical units do not add "
           "physical cores.");
  }

  std::uint64_t host_memory_total = 0;
  for (const auto& spec_space : spec.memory_spaces) {
    CompiledMemorySpace memory;
    memory.id = spec_space.id;
    memory.domain = spec_space.domain;
    memory.bytes = spec_space.bytes;
    memory.alignment = spec_space.alignment;
    memory.local = spec_space.local;
    memory.owner = spec_space.owner;
    if (is_host_domain(spec_space.domain)) {
      if (!spec_space.local) {
        reject("Host memory space '" + memory.id +
               "' must be local; remote host memory is not implemented.");
      }
      memory.available = true;
      memory.allocator = "HostMemoryEngine";
      memory.detail =
          "Host-backed memory space with a process-local allocation limit. "
          "It is not VRAM, pinned memory or unified memory.";
      if (spec_space.bytes >
          std::numeric_limits<std::uint64_t>::max() - host_memory_total) {
        reject("Host memory space total overflows the supported range.");
      } else {
        host_memory_total += spec_space.bytes;
      }
    } else {
      memory.available = false;
      memory.allocator = "none";
      memory.detail =
          "No allocator is implemented for domain '" + spec_space.domain +
          "'. The space is a contract boundary, not fabricated capacity.";
    }
    device.memory_spaces.push_back(std::move(memory));
  }
  if (host_memory_total == 0) {
    reject("The architecture has no available host-memory space.");
  } else if (!cpu.value().host_memory.available_known ||
             cpu.value().host_memory.effective_available_bytes == 0) {
    reject("Measured effective host memory is unavailable.");
  } else if (host_memory_total >
             cpu.value().host_memory.effective_available_bytes) {
    reject("Architecture requests " + std::to_string(host_memory_total) +
           " host-memory bytes, exceeding measured effective availability of " +
           std::to_string(cpu.value().host_memory.effective_available_bytes) +
           " bytes.");
  }

  for (const auto& spec_link : spec.interconnects) {
    CompiledInterconnect link;
    link.id = spec_link.id;
    link.from = spec_link.from;
    link.to = spec_link.to;
    link.mechanism = spec_link.mechanism;
    link.synchronization = spec_link.synchronization;
    link.local = spec_link.local;
    link.bandwidth_bytes_per_second = spec_link.bandwidth_bytes_per_second;
    link.latency_ns = spec_link.latency_ns;
    link.measured = spec_link.measured;

    const bool from_known =
        find_processing_unit(device, link.from) != nullptr ||
        find_memory_space(device, link.from) != nullptr;
    const bool to_known =
        find_processing_unit(device, link.to) != nullptr ||
        find_memory_space(device, link.to) != nullptr;
    if (!from_known || !to_known) {
      link.detail = "Interconnect endpoint is not a compiled unit or memory "
                    "space.";
    } else if (link.mechanism != "host_memcpy" &&
               link.mechanism != "memcpy") {
      link.detail = "Transfer mechanism '" + link.mechanism +
                    "' has no implementation. No instantaneous transfer is "
                    "assumed.";
    } else if (!link.local) {
      link.detail = "Non-local transfer mechanisms are not implemented.";
    } else if (link.synchronization != "synchronous") {
      link.detail = "Synchronization '" + link.synchronization +
                    "' is not implemented; host transfers are synchronous.";
    } else {
      link.supported = true;
      link.detail =
          "Host memcpy mechanism. Transfer duration and bandwidth are measured "
          "when a transfer is performed; no fixed latency is assumed.";
    }
    if (!link.supported) {
      reject("Interconnect '" + link.id + "' is not supported: " +
             link.detail);
    }
    if (link.measured &&
        (link.bandwidth_bytes_per_second == 0 || link.latency_ns == 0)) {
      device.warnings.push_back(
          "Interconnect '" + link.id +
          "' is marked measured but does not report bandwidth and latency; "
          "AvanT treats the values as unknown.");
    }
    device.interconnects.push_back(std::move(link));
  }

  for (const auto& unit : device.processing_units) {
    if (unit.executable && !has_supported_link_to_host_memory(device, unit.id)) {
      reject("Executable processing unit '" + unit.id +
             "' is not connected to an available host-memory space.");
    }
  }

  bool any_available_queue = false;
  for (const auto& spec_queue : spec.queues) {
    CompiledQueue queue;
    queue.id = spec_queue.id;
    queue.depth = spec_queue.depth;
    queue.policy = spec_queue.policy;
    if (spec_queue.policy == "fifo") {
      queue.available = true;
      queue.detail =
          "FIFO execution queue. The current runtime executes one request "
          "synchronously; queue depth is a validated limit.";
      any_available_queue = true;
    } else {
      queue.detail = "Queue policy '" + spec_queue.policy +
                     "' is not implemented; FIFO is the only supported "
                     "policy.";
      reject("Queue '" + queue.id + "' is not supported: " + queue.detail);
    }
    device.queues.push_back(std::move(queue));
  }
  if (!any_available_queue) {
    reject("The architecture has no available execution queue.");
  }

  if (spec.scheduling_policy != "fifo") {
    reject("Scheduling policy '" + spec.scheduling_policy +
           "' is not implemented; FIFO is the only supported policy.");
  }
  if (spec.isolation != "process-local") {
    reject("Workload isolation '" + spec.isolation +
           "' is not implemented; process-local isolation is the only "
           "supported mode.");
  }

  if (device.kind == "software_gpu") {
    device.execution_class = "cpu";
    device.executor = "cpu-runtime";
    device.warnings.push_back(
        "This is a software GPU composed from logical processing units. It "
        "executes on the host CPU through cpu-matmul and is not physical GPU "
        "acceleration.");
  }
  device.warnings.push_back(
      "Logical processing units do not add physical CPU cores or physical "
      "memory capacity.");
  device.warnings.push_back(
      "Memory limits are process-local; they are not machine-wide leases.");
  device.warnings.push_back(
      "Only the matmul operation with uint64 values is executable in this "
      "build.");
  device.limitations = {
      "No physical GPU, CUDA, HIP, Vulkan or SYCL backend is implemented.",
      "No kernel generation or code generation is performed; the pipeline "
      "composes existing software execution structures.",
      "No network interconnect, distributed execution or remote memory "
      "transport is implemented.",
      "The current executor runs one request synchronously; queue depth is a "
      "validated configuration limit, not a concurrent scheduler.",
  };

  device.executable = executable;
  device.state = executable ? DeviceState::configured : DeviceState::unavailable;
  if (executable) {
    device.reasons.push_back(
        "Architecture compiled into a configured software device. Execution "
        "validation is still required before it is considered operational.");
  }
  return device;
}

std::string to_json(const CompiledDevice& device) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(device.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(device.generated_at) << ",\n";
  out << "  \"id\": " << json::quote(device.id) << ",\n";
  out << "  \"kind\": " << json::quote(device.kind) << ",\n";
  out << "  \"provenance\": " << json::quote(device.provenance) << ",\n";
  out << "  \"workload\": " << json::quote(device.workload) << ",\n";
  out << "  \"backend\": " << json::quote(device.backend) << ",\n";
  out << "  \"execution_class\": " << json::quote(device.execution_class)
      << ",\n";
  out << "  \"executor\": " << json::quote(device.executor) << ",\n";
  out << "  \"executable\": " << (device.executable ? "true" : "false")
      << ",\n";
  out << "  \"software_emulation\": "
      << (device.software_emulation ? "true" : "false") << ",\n";
  out << "  \"state\": " << json::quote(device_state_name(device.state))
      << ",\n";
  out << "  \"worker_threads\": " << device.worker_threads << ",\n";
  out << "  \"scheduling\": {\n";
  out << "    \"policy\": " << json::quote(device.scheduling_policy) << ",\n";
  out << "    \"isolation\": " << json::quote(device.isolation) << "\n";
  out << "  },\n";
  out << "  \"processing_units\": [\n";
  for (std::size_t index = 0; index < device.processing_units.size(); ++index) {
    write_unit(out, device.processing_units[index], "    ");
    out << (index + 1 == device.processing_units.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"memory_spaces\": [\n";
  for (std::size_t index = 0; index < device.memory_spaces.size(); ++index) {
    write_memory(out, device.memory_spaces[index], "    ");
    out << (index + 1 == device.memory_spaces.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"interconnects\": [\n";
  for (std::size_t index = 0; index < device.interconnects.size(); ++index) {
    write_interconnect(out, device.interconnects[index], "    ");
    out << (index + 1 == device.interconnects.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"queues\": [\n";
  for (std::size_t index = 0; index < device.queues.size(); ++index) {
    write_queue(out, device.queues[index], "    ");
    out << (index + 1 == device.queues.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"reasons\": " << json::array(device.reasons) << ",\n";
  out << "  \"warnings\": " << json::array(device.warnings) << ",\n";
  out << "  \"limitations\": " << json::array(device.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
