// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/construction/construction.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "avant/core/json.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

bool contains(const std::vector<std::string>& values, std::string_view value) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

bool dtype_matches(std::string_view left, std::string_view right) {
  const auto parsed_left = compute::parse_dtype(left);
  const auto parsed_right = compute::parse_dtype(right);
  return parsed_left.ok() && parsed_right.ok() &&
         compute::dtype_name(parsed_left.value()) ==
             compute::dtype_name(parsed_right.value());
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

bool unit_linked_to_space(const CompiledDevice& device,
                          std::string_view unit_id,
                          std::string_view space_id);

const CompiledProcessingUnit* select_unit(const CompiledDevice& device,
                                          const DeviceExecutionRequest& request,
                                          std::string_view space_id = {}) {
  for (const auto& unit : device.processing_units) {
    if (!unit.executable || !contains(unit.operations, request.operation) ||
        !std::any_of(unit.dtypes.begin(), unit.dtypes.end(),
                     [&request](const std::string& configured) {
                       return dtype_matches(configured, request.dtype);
                     })) {
      continue;
    }
    if (!space_id.empty() && !unit_linked_to_space(device, unit.id, space_id)) {
      continue;
    }
    return &unit;
  }
  return nullptr;
}

bool unit_linked_to_space(const CompiledDevice& device,
                          std::string_view unit_id,
                          std::string_view space_id) {
  for (const auto& link : device.interconnects) {
    if (!link.supported) {
      continue;
    }
    if ((link.from == unit_id && link.to == space_id) ||
        (link.from == space_id && link.to == unit_id)) {
      return true;
    }
  }
  return false;
}

bool space_has_executable_unit(const CompiledDevice& device,
                               std::string_view space_id) {
  for (const auto& unit : device.processing_units) {
    if (unit.executable && unit_linked_to_space(device, unit.id, space_id)) {
      return true;
    }
  }
  return false;
}

bool spaces_linked(const CompiledDevice& device, std::string_view left,
                   std::string_view right) {
  if (left == right) {
    return true;
  }
  for (const auto& link : device.interconnects) {
    if (!link.supported) {
      continue;
    }
    if ((link.from == left && link.to == right) ||
        (link.from == right && link.to == left)) {
      return true;
    }
  }
  return false;
}

bool space_supports_graph(const CompiledDevice& device,
                          std::string_view space_id,
                          const compute::ComputeGraph& graph) {
  std::map<std::string, compute::DType> dtypes;
  for (const auto& input : graph.inputs) {
    dtypes[input.id] = input.dtype;
  }
  std::vector<bool> resolved(graph.nodes.size(), false);
  std::size_t remaining = graph.nodes.size();
  bool progress = true;
  while (remaining > 0 && progress) {
    progress = false;
    for (std::size_t index = 0; index < graph.nodes.size(); ++index) {
      if (resolved[index]) {
        continue;
      }
      const auto& node = graph.nodes[index];
      if (!std::all_of(node.inputs.begin(), node.inputs.end(),
                       [&dtypes](const std::string& input) {
                         return dtypes.contains(input);
                       })) {
        continue;
      }
      if (!node.memory_space.empty()) {
        const CompiledMemorySpace* target =
            find_memory_space(device, node.memory_space);
        if (target == nullptr || !target->available || !target->host_backed ||
            !spaces_linked(device, space_id, node.memory_space)) {
          continue;
        }
        dtypes[node.id] = dtypes[node.inputs.front()];
        resolved[index] = true;
        --remaining;
        progress = true;
        continue;
      }
      const std::string dtype_name =
          compute::dtype_name(dtypes[node.inputs.front()]);
      bool found = false;
      for (const auto& unit : device.processing_units) {
        if (!unit.executable || !contains(unit.operations, node.operation) ||
            !unit_linked_to_space(device, unit.id, space_id) ||
            (unit.backend == "cpu-kernel" && device.backend == "cpu-matmul")) {
          continue;
        }
        if (std::any_of(unit.dtypes.begin(), unit.dtypes.end(),
                        [&dtype_name](const std::string& configured) {
                          return dtype_matches(configured, dtype_name);
                        })) {
          found = true;
          break;
        }
      }
      if (!found) {
        return false;
      }
      dtypes[node.id] = dtypes[node.inputs.front()];
      resolved[index] = true;
      --remaining;
      progress = true;
    }
  }
  // A cycle cannot be routed; leave it to execution to report the cycle.
  return true;
}

const CompiledQueue* select_queue(const CompiledDevice& device,
                                  std::string_view queue_id) {
  for (const auto& queue : device.queues) {
    if (queue.available && (queue_id.empty() || queue.id == queue_id)) {
      return &queue;
    }
  }
  return nullptr;
}

}  // namespace

Status DeviceRegistry::register_device(CompiledDevice device) {
  if (device.id.empty()) {
    return Status(StatusCode::invalid_argument,
                  "compiled device id must not be empty");
  }
  std::lock_guard lock(mutex_);
  const auto [iterator, inserted] =
      devices_.emplace(device.id, std::move(device));
  if (!inserted) {
    return Status(StatusCode::invalid_argument,
                  "device '" + iterator->first + "' is already registered");
  }
  return Status::Ok();
}

const CompiledDevice* DeviceRegistry::find(std::string_view id) const {
  std::lock_guard lock(mutex_);
  const auto iterator = devices_.find(id);
  return iterator == devices_.end() ? nullptr : &iterator->second;
}

Result<CompiledDevice> DeviceRegistry::snapshot(std::string_view id) const {
  std::lock_guard lock(mutex_);
  const auto iterator = devices_.find(id);
  if (iterator == devices_.end()) {
    return Status(StatusCode::not_found,
                  "device '" + std::string(id) + "' is not registered");
  }
  return iterator->second;
}

std::vector<CompiledDevice> DeviceRegistry::devices() const {
  std::lock_guard lock(mutex_);
  std::vector<CompiledDevice> result;
  result.reserve(devices_.size());
  for (const auto& [id, device] : devices_) {
    (void)id;
    result.push_back(device);
  }
  return result;
}

Status DeviceRegistry::set_state(std::string_view id, DeviceState state) {
  std::lock_guard lock(mutex_);
  const auto iterator = devices_.find(id);
  if (iterator == devices_.end()) {
    return Status(StatusCode::not_found,
                  "device '" + std::string(id) + "' is not registered");
  }
  iterator->second.state = state;
  return Status::Ok();
}

bool DeviceRegistry::erase(std::string_view id) {
  std::lock_guard lock(mutex_);
  return devices_.erase(std::string(id)) != 0;
}

std::size_t DeviceRegistry::size() const {
  std::lock_guard lock(mutex_);
  return devices_.size();
}

ExecutionReport graph_execution_report(const DeviceExecutionRequest& request,
                                       const compute::GraphExecutionReport& graph,
                                       const CompiledDevice& device) {
  ExecutionReport report;
  report.schema = std::string(kExecutionSchema);
  report.workload = request.operation;
  report.device_id = graph.device_id;
  report.backend = graph.backend;
  report.provenance = graph.provenance;
  report.device_kind = graph.device_kind;
  report.execution_class = graph.execution_class;
  report.queue_id = graph.queue_id;
  report.memory_space = graph.memory_space;
  report.software_emulation = graph.software_emulation;
  report.succeeded = graph.succeeded;
  report.state = graph.state;
  report.termination_reason = graph.termination_reason;
  report.started_at = graph.started_at;
  report.finished_at = graph.finished_at;
  report.requested_threads = graph.threads;
  report.logical_cores = device.logical_cores;
  report.effective_cpu_cores = device.effective_cpu_cores;
  report.cpu_limit_source = device.cpu_limit_source;
  report.matrix_size = request.matrix_size;
  report.working_set_bytes = graph.memory_peak_bytes;
  report.node_count = graph.node_count;
  report.memory_current_bytes = graph.memory_current_bytes;
  report.memory_peak_bytes = graph.memory_peak_bytes;
  report.wall_time_us = graph.wall_time_us;
  report.cpu_time_us = graph.cpu_time_us;
  report.thread_utilization_percent = execution_thread_utilization_percent(
      graph.cpu_time_us, graph.wall_time_us, graph.threads);
  report.peak_rss_bytes = process_peak_rss_bytes();
  for (const auto& space : device.memory_spaces) {
    if (space.id == graph.memory_space) {
      report.memory_domain = space.domain;
      break;
    }
  }
  report.reasons = graph.reasons;
  report.warnings = graph.warnings;
  if (report.memory_domain.empty()) {
    report.warnings.push_back(
        "Graph execution did not expose a memory-space domain; the memory "
        "domain is reported as unknown rather than guessed.");
  }
  report.warnings.push_back(
      "Graph execution is advisory: it does not acquire a process-local "
      "reservation. The compiled memory limit bounds allocations, but the "
      "reservation fields remain false.");
  report.timeout_ms = graph.timeout_ms;
  report.timed_out = graph.state == ExecutionState::timed_out;
  report.cancelled = graph.state == ExecutionState::cancelled;
  for (const auto& output : graph.outputs) {
    report.checksum += output.checksum;
  }
  for (const auto& node : graph.nodes) {
    if (node.succeeded) {
      report.processing_unit = node.unit;
      break;
    }
  }
  return report;
}

Result<ExecutionReport> execute_device(
    const CompiledDevice& device, const DeviceExecutionRequest& request) {
  if (!device.executable || device.state == DeviceState::unavailable) {
    return Status(StatusCode::unsupported,
                  "compiled device '" + device.id +
                      "' is not executable; construction did not validate a "
                      "runtime path");
  }
  const CompiledProcessingUnit* unit = nullptr;
  const CompiledMemorySpace* memory = nullptr;
  for (const auto& space : device.memory_spaces) {
    if (!space.available || !space.host_backed) {
      continue;
    }
    unit = select_unit(device, request, space.id);
    if (unit != nullptr) {
      memory = &space;
      break;
    }
  }
  if (unit == nullptr) {
    if (select_unit(device, request) == nullptr) {
      return Status(StatusCode::unsupported,
                    "no executable processing unit supports operation '" +
                        request.operation + "' with dtype '" + request.dtype +
                        "'");
    }
    return Status(StatusCode::resource_exhausted,
                  "no executable processing unit has a connected available "
                  "host-memory space");
  }
  const CompiledQueue* queue = select_queue(device, request.queue_id);
  if (queue == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "queue '" + request.queue_id +
                      "' is not available on compiled device '" + device.id +
                      "'");
  }
  const unsigned threads =
      request.threads == 0 ? device.worker_threads : request.threads;
  if (threads == 0) {
    return Status(StatusCode::invalid_argument,
                  "compiled device has no worker threads");
  }
  if (threads > device.worker_threads) {
    return Status(StatusCode::resource_exhausted,
                  "requested " + std::to_string(threads) +
                      " thread(s), but the compiled device allows " +
                      std::to_string(device.worker_threads));
  }
  if (request.matrix_size < 2) {
    return Status(StatusCode::invalid_argument,
                  "matrix_size must be at least 2");
  }

  if (request.operation != "matmul" || request.dtype != "uint64") {
    auto graph = compute::make_benchmark_graph(
        request.operation, request.dtype, request.matrix_size);
    if (!graph.ok()) {
      return graph.status();
    }
    DeviceWorkloadRequest workload;
    workload.document = compute::to_json(graph.value());
    workload.threads = request.threads;
    workload.timeout_ms = request.timeout_ms;
    workload.queue_id = request.queue_id;
    workload.memory_space = memory->id;
    auto report = execute_workload(device, workload);
    if (!report.ok()) {
      return report.status();
    }
    return graph_execution_report(request, report.value(), device);
  }

  auto backend = create_backend(device.backend);
  if (!backend.ok()) {
    return backend.status();
  }
  BackendExecutionRequest backend_request;
  backend_request.operation = request.operation;
  backend_request.dtype = request.dtype;
  backend_request.matrix_size = request.matrix_size;
  backend_request.threads = threads;
  backend_request.timeout_ms = request.timeout_ms;
  // `memory->bytes` is a capacity limit, not the workload demand. Passing it
  // as a backend reservation makes a machine backed to the full snapshot fail
  // as soon as normal host memory use changes. Zero asks the backend to use
  // its measured working-set estimate and current availability.
  backend_request.ram_bytes = 0;

  auto report = backend.value()->execute(backend_request);
  if (!report.ok()) {
    return report.status();
  }

  report.value().device_id = device.id;
  report.value().backend = device.backend;
  report.value().provenance = device.provenance;
  report.value().device_kind = device.kind;
  report.value().execution_class = device.execution_class;
  report.value().queue_id = queue->id;
  report.value().processing_unit = unit->id;
  report.value().memory_space = memory->id;
  report.value().software_emulation = device.software_emulation;
  if (device.software_emulation) {
    report.value().warnings.push_back(
        "This execution used a CPU-backed software GPU. It is software "
        "execution on the host CPU, not physical GPU acceleration.");
  }
  report.value().warnings.push_back(
      "Execution used processing unit '" + unit->id + "', queue '" +
      queue->id + "' and memory space '" + memory->id +
      "' from the compiled device composition.");
  return report;
}

Result<ExecutionReport> execute_device(
    DeviceRegistry& registry, std::string_view device_id,
    const DeviceExecutionRequest& request) {
  auto device = registry.snapshot(device_id);
  if (!device.ok()) {
    return device.status();
  }
  auto report = execute_device(device.value(), request);
  if (report.ok() && report.value().succeeded) {
    const Status updated = registry.set_state(device_id, DeviceState::available);
    if (!updated.ok()) {
      return updated;
    }
  }
  return report;
}

Result<compute::GraphExecutionReport> execute_workload(
    const CompiledDevice& device, const DeviceWorkloadRequest& request) {
  if (!device.executable || device.state == DeviceState::unavailable) {
    return Status(StatusCode::unsupported,
                  "compiled device '" + device.id +
                      "' is not executable; construction did not validate a "
                      "runtime path");
  }
  auto graph = compute::parse_compute_graph(request.document);
  if (!graph.ok()) {
    return graph.status();
  }
  const CompiledMemorySpace* memory = nullptr;
  if (request.memory_space.empty()) {
    for (const auto& space : device.memory_spaces) {
      if (space.available && space.host_backed &&
          space_supports_graph(device, space.id, graph.value())) {
        memory = &space;
        break;
      }
    }
    if (memory == nullptr) {
      for (const auto& space : device.memory_spaces) {
        if (space.available && space.host_backed &&
            space_has_executable_unit(device, space.id)) {
          memory = &space;
          break;
        }
      }
    }
    if (memory == nullptr) {
      for (const auto& space : device.memory_spaces) {
        if (space.available && space.host_backed) {
          memory = &space;
          break;
        }
      }
    }
  } else {
    for (const auto& space : device.memory_spaces) {
      if (space.available && space.host_backed &&
          space.id == request.memory_space) {
        memory = &space;
        break;
      }
    }
  }
  if (memory == nullptr) {
    if (!request.memory_space.empty()) {
      return Status(StatusCode::not_found,
                    "memory space '" + request.memory_space +
                        "' is not available or is not host-backed on compiled "
                        "device '" + device.id + "'");
    }
    return Status(StatusCode::resource_exhausted,
                  "compiled device has no available host-backed memory space");
  }
  const CompiledQueue* queue = select_queue(device, request.queue_id);
  if (queue == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "queue '" + request.queue_id +
                      "' is not available on compiled device '" + device.id +
                      "'");
  }
  const unsigned threads =
      request.threads == 0 ? device.worker_threads : request.threads;
  if (threads == 0) {
    return Status(StatusCode::invalid_argument,
                  "compiled device has no worker threads");
  }
  if (threads > device.worker_threads) {
    return Status(StatusCode::resource_exhausted,
                  "requested " + std::to_string(threads) +
                      " thread(s), but the compiled device allows " +
                      std::to_string(device.worker_threads));
  }
  if (device.backend != "cpu-kernel" && device.backend != "cpu-matmul") {
    return Status(StatusCode::unsupported,
                  "backend '" + device.backend +
                      "' has no graph execution path");
  }
  auto memory_runtime = ConstructedMemory::create(device);
  if (!memory_runtime.ok()) {
    return memory_runtime.status();
  }
  const std::string space_id = memory->id;
  const std::size_t alignment = memory->alignment;
  compute::GraphExecutionContext context;
  context.device_id = device.id;
  context.device_kind = device.kind;
  context.backend = device.backend;
  context.provenance = device.provenance;
  context.execution_class = device.execution_class;
  context.queue_id = queue->id;
  context.memory_space = space_id;
  context.software_emulation = device.software_emulation;
  context.threads = threads;
  context.timeout_ms = request.timeout_ms;
  context.allocate =
      [&memory_runtime, space_id, alignment](std::uint64_t bytes) {
        return memory_runtime.value().allocate(space_id, bytes, alignment);
      };
  context.allocate_space =
      [&memory_runtime, &device](std::string_view space,
                                 std::uint64_t bytes) {
        const CompiledMemorySpace* compiled =
            find_memory_space(device, space);
        const std::size_t space_alignment =
            compiled == nullptr ? 64 : compiled->alignment;
        return memory_runtime.value().allocate(space, bytes, space_alignment);
      };
  context.transfer = [&memory_runtime](
                         std::string_view from, std::string_view to,
                         const void* source, void* destination,
                         std::uint64_t bytes)
      -> Result<compute::GraphTransferReport> {
    auto transfer =
        memory_runtime.value().transfer(from, to, source, destination, bytes);
    if (!transfer.ok()) {
      return transfer.status();
    }
    return compute::GraphTransferReport{
        transfer.value().from, transfer.value().to, transfer.value().link_id,
        transfer.value().bytes, transfer.value().duration_ns,
        transfer.value().duration_us, transfer.value().verified};
  };
  context.memory_stats = [&memory_runtime] {
    return memory_runtime.value().aggregate_stats();
  };
  context.select_placement =
      [&device, space_id](const compute::GraphNode& node,
                          compute::DType dtype)
      -> Result<compute::NodePlacement> {
    const std::string target_space =
        node.memory_space.empty() ? space_id : node.memory_space;
    const CompiledMemorySpace* memory =
        find_memory_space(device, target_space);
    if (memory == nullptr || !memory->available || !memory->host_backed) {
      return Status(StatusCode::not_found,
                    "memory space '" + target_space +
                        "' is not available and host-backed on compiled "
                        "device '" +
                        device.id + "'");
    }
    const std::string dtype_name = compute::dtype_name(dtype);
    const CompiledProcessingUnit* selected = nullptr;
    if (!node.unit.empty()) {
      selected = find_processing_unit(device, node.unit);
      if (selected == nullptr) {
        return Status(StatusCode::not_found,
                      "processing unit '" + node.unit +
                          "' is not part of compiled device '" + device.id +
                          "'");
      }
      if (!selected->executable) {
        return Status(StatusCode::unsupported,
                      "processing unit '" + selected->id +
                          "' is not executable");
      }
      if (!contains(selected->operations, node.operation)) {
        return Status(StatusCode::unsupported,
                      "processing unit '" + selected->id +
                          "' does not declare operation '" + node.operation +
                          "'");
      }
      if (!std::any_of(selected->dtypes.begin(), selected->dtypes.end(),
                       [&dtype_name](const std::string& configured) {
                         return dtype_matches(configured, dtype_name);
                       })) {
        return Status(StatusCode::unsupported,
                      "processing unit '" + selected->id +
                          "' does not declare dtype '" + dtype_name + "'");
      }
      if (!unit_linked_to_space(device, selected->id, target_space)) {
        return Status(
            StatusCode::unsupported,
            "processing unit '" + selected->id +
                "' is not connected to memory space '" + target_space + "'");
      }
    } else {
      for (const auto& unit : device.processing_units) {
        if (!unit.executable || !contains(unit.operations, node.operation) ||
            !unit_linked_to_space(device, unit.id, target_space)) {
          continue;
        }
        if (std::any_of(unit.dtypes.begin(), unit.dtypes.end(),
                        [&dtype_name](const std::string& configured) {
                          return dtype_matches(configured, dtype_name);
                        })) {
          selected = &unit;
          break;
        }
      }
      if (selected == nullptr) {
        return Status(
            StatusCode::unsupported,
            "no executable processing unit connected to memory space '" +
                target_space + "' supports operation '" + node.operation +
                "' with dtype '" + dtype_name + "'");
      }
    }
    if (selected->backend == "cpu-kernel" &&
        device.backend == "cpu-matmul") {
      return Status(StatusCode::unsupported,
                    "unit '" + selected->id +
                        "' requires cpu-kernel but the device backend is "
                        "cpu-matmul");
    }
    return compute::NodePlacement{selected->id, selected->backend,
                                  target_space};
  };
  auto report = compute::execute_graph(graph.value(), context);
  if (!report.ok()) {
    return report.status();
  }
  if (report.value().max_active_nodes > 1) {
    report.value().warnings.push_back(
        "Independent workload nodes executed concurrently on the selected "
        "processing units; dependent nodes still wait for their inputs. "
        "Queue depth remains a configuration limit.");
  } else {
    report.value().warnings.push_back(
        "Workload nodes executed sequentially on the selected processing "
        "units; queue depth is a configuration limit, not concurrent "
        "scheduling.");
  }
  if (device.software_emulation) {
    report.value().warnings.push_back(
        "This execution used a CPU-backed software GPU. It is software "
        "execution on the host CPU, not physical GPU acceleration.");
  }
  return report;
}

Result<compute::GraphExecutionReport> execute_workload(
    DeviceRegistry& registry, std::string_view device_id,
    const DeviceWorkloadRequest& request) {
  auto device = registry.snapshot(device_id);
  if (!device.ok()) {
    return device.status();
  }
  auto report = execute_workload(device.value(), request);
  if (report.ok() && report.value().succeeded) {
    const Status updated = registry.set_state(device_id, DeviceState::available);
    if (!updated.ok()) {
      return updated;
    }
  }
  return report;
}

const ConstructedMemory::SpaceRuntime* ConstructedMemory::find_space(
    std::string_view space_id) const {
  for (const auto& space : spaces_) {
    if (space.id == space_id) {
      return &space;
    }
  }
  return nullptr;
}

const CompiledInterconnect* ConstructedMemory::find_link(
    std::string_view from, std::string_view to) const {
  for (const auto& link : links_) {
    if ((link.from == from && link.to == to) ||
        (link.from == to && link.to == from)) {
      return &link;
    }
  }
  return nullptr;
}

Result<ConstructedMemory> ConstructedMemory::create(
    const CompiledDevice& device) {
  ConstructedMemory memory;
  for (const auto& space : device.memory_spaces) {
    if (!space.available || !space.host_backed) {
      continue;
    }
    auto engine = HostMemoryEngine::create(space.bytes);
    if (!engine.ok()) {
      return engine.status();
    }
    memory.spaces_.push_back(SpaceRuntime{space.id, space.domain, true,
                                          std::move(engine.value())});
  }
  for (const auto& link : device.interconnects) {
    if (link.supported) {
      memory.links_.push_back(link);
    }
  }
  return memory;
}

Result<HostAllocation> ConstructedMemory::allocate(
    std::string_view space_id, std::uint64_t bytes,
    std::size_t alignment) const {
  const SpaceRuntime* space = find_space(space_id);
  if (space == nullptr) {
    return Status(StatusCode::not_found,
                  "memory space '" + std::string(space_id) +
                      "' is not part of this constructed device");
  }
  if (!space->host_backed) {
    return Status(StatusCode::unsupported,
                  "memory space '" + std::string(space_id) +
                      "' has no allocator in this build");
  }
  return space->engine.allocate(bytes, alignment);
}

Result<MemoryTransferReport> ConstructedMemory::transfer(
    std::string_view from, std::string_view to, const void* source,
    void* destination, std::uint64_t bytes) const {
  if (bytes == 0) {
    return Status(StatusCode::invalid_argument,
                  "transfer size must be greater than zero");
  }
  if (source == nullptr || destination == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "transfer source and destination must not be null");
  }
  if (bytes > std::numeric_limits<std::size_t>::max()) {
    return Status(StatusCode::resource_exhausted,
                  "transfer size exceeds the host address space");
  }
  const auto source_address = reinterpret_cast<std::uintptr_t>(source);
  const auto destination_address =
      reinterpret_cast<std::uintptr_t>(destination);
  if (source_address < destination_address + bytes &&
      destination_address < source_address + bytes) {
    return Status(StatusCode::invalid_argument,
                  "transfer source and destination must not overlap");
  }
  const SpaceRuntime* source_space = find_space(from);
  const SpaceRuntime* destination_space = find_space(to);
  if (source_space == nullptr || destination_space == nullptr) {
    return Status(StatusCode::not_found,
                  "transfer endpoint is not a host-backed memory space");
  }
  if (!source_space->host_backed || !destination_space->host_backed) {
    return Status(StatusCode::unsupported,
                  "transfer endpoints must be host-backed memory spaces");
  }

  const CompiledInterconnect* link = nullptr;
  if (from != to) {
    link = find_link(from, to);
    if (link == nullptr) {
      return Status(StatusCode::not_found,
                    "no supported interconnect connects memory spaces '" +
                        std::string(from) + "' and '" + std::string(to) +
                        "'");
    }
  }

  const auto start = std::chrono::steady_clock::now();
  std::memmove(destination, source, static_cast<std::size_t>(bytes));
  const auto finish = std::chrono::steady_clock::now();
  const auto elapsed_ns = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start)
          .count());
  const auto duration_ns = std::max<std::uint64_t>(1, elapsed_ns);
  const auto duration_us = duration_ns / 1000ULL;
  MemoryTransferReport report;
  report.schema = "avant.transfer/v1";
  report.from = std::string(from);
  report.to = std::string(to);
  report.mechanism = link == nullptr ? "host_memcpy" : link->mechanism;
  report.local = link == nullptr ? true : link->local;
  report.measured = true;
  report.verified = std::memcmp(destination, source,
                                static_cast<std::size_t>(bytes)) == 0;
  report.bytes = bytes;
  report.duration_ns = duration_ns;
  report.duration_us = duration_us;
  if (link != nullptr) {
    report.link_id = link->id;
    report.synchronization = link->synchronization;
    report.declared_bandwidth_bytes_per_second =
        link->bandwidth_bytes_per_second;
    report.declared_latency_ns = link->latency_ns;
  }
  if (duration_ns > 0 &&
      bytes <= std::numeric_limits<std::uint64_t>::max() / 1'000'000'000ULL) {
    report.bandwidth_bytes_per_second =
        (bytes * 1'000'000'000ULL) / duration_ns;
  }
  report.detail =
      "Measured host memcpy. The transfer is not modeled as instantaneous; "
      "cross-domain and remote transfers are unsupported.";
  if (link != nullptr) {
    report.detail += " Transfer used interconnect '" + link->id + "'.";
  } else {
    report.detail += " Same-space transfers do not require an interconnect.";
  }
  return report;
}

MemoryStats ConstructedMemory::stats(std::string_view space_id) const {
  const SpaceRuntime* space = find_space(space_id);
  return space == nullptr ? MemoryStats{} : space->engine.stats();
}

MemoryStats ConstructedMemory::aggregate_stats() const {
  MemoryStats total;
  for (const auto& space : spaces_) {
    const MemoryStats stats = space.engine.stats();
    total.limit_bytes += stats.limit_bytes;
    total.current_bytes += stats.current_bytes;
    total.peak_bytes += stats.peak_bytes;
    total.allocation_count += stats.allocation_count;
  }
  return total;
}

bool ConstructedMemory::has_space(std::string_view space_id) const {
  return find_space(space_id) != nullptr;
}

std::string to_json(const MemoryTransferReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"from\": " << json::quote(report.from) << ",\n";
  out << "  \"to\": " << json::quote(report.to) << ",\n";
  out << "  \"link_id\": " << json::quote(report.link_id) << ",\n";
  out << "  \"mechanism\": " << json::quote(report.mechanism) << ",\n";
  out << "  \"synchronization\": " << json::quote(report.synchronization)
      << ",\n";
  out << "  \"local\": " << (report.local ? "true" : "false") << ",\n";
  out << "  \"measured\": " << (report.measured ? "true" : "false") << ",\n";
  out << "  \"verified\": " << (report.verified ? "true" : "false") << ",\n";
  out << "  \"bytes\": " << report.bytes << ",\n";
  out << "  \"duration_ns\": " << report.duration_ns << ",\n";
  out << "  \"duration_us\": " << report.duration_us << ",\n";
  out << "  \"bandwidth_bytes_per_second\": "
      << report.bandwidth_bytes_per_second << ",\n";
  out << "  \"declared_bandwidth_bytes_per_second\": "
      << report.declared_bandwidth_bytes_per_second << ",\n";
  out << "  \"declared_latency_ns\": " << report.declared_latency_ns
      << ",\n";
  out << "  \"detail\": " << json::quote(report.detail) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
