// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "avant/compute/graph.hpp"
#include "avant/construction/backend.hpp"
#include "avant/core/result.hpp"
#include "avant/device/device.hpp"
#include "avant/memory/host_memory.hpp"
#include "avant/runtime/execution.hpp"

namespace avant {

enum class ProcessingUnitKind {
  general,
  matrix,
  tensor,
  vector,
  parallel,
  reduction,
  transform,
  specialized,
};

[[nodiscard]] const char* processing_unit_kind_name(
    ProcessingUnitKind kind) noexcept;

struct ProcessingUnitSpec {
  std::string id;
  ProcessingUnitKind kind = ProcessingUnitKind::matrix;
  // Execution instances represented by this entry. This remains bounded by
  // worker threads; use logical_units for artificial quantity.
  unsigned count = 1;
  // Artificial units represented by this group. This does not multiply the
  // worker-thread count.
  std::uint64_t logical_units = 1;
  unsigned threads = 1;
  std::vector<std::string> operations = {"matmul"};
  std::vector<std::string> dtypes = {"uint64"};
  std::vector<std::string> input_types = {"tensor"};
  std::vector<std::string> output_types = {"tensor"};
  std::string execution = "auto";
  std::string parallelism = "data";
  std::uint64_t memory_bytes = 0;
  std::string provenance = "declared";
  std::string measurement = "unmeasured";
};

struct MemorySpaceSpec {
  std::string id;
  std::string domain = "host_ram";
  std::string backing = "host";
  std::uint64_t bytes = 0;
  std::size_t alignment = 64;
  bool local = true;
  std::string owner;
  std::string controller;
  std::string provenance = "declared";
  bool measured = false;
};

struct InterconnectSpec {
  std::string id;
  std::string from;
  std::string to;
  std::string mechanism = "host_memcpy";
  std::string synchronization = "synchronous";
  bool local = true;
  std::uint64_t bandwidth_bytes_per_second = 0;
  std::uint64_t latency_ns = 0;
  bool measured = false;
};

struct ExecutionQueueSpec {
  std::string id;
  unsigned depth = 1;
  std::string policy = "fifo";
};

struct ArchitectureSpec {
  std::string schema;
  std::string id;
  std::string kind = "cpu";
  std::string provenance = "physical";
  std::string workload = "general";
  std::string backend_id = "cpu-matmul";
  std::vector<ProcessingUnitSpec> processing_units;
  std::vector<MemorySpaceSpec> memory_spaces;
  std::vector<InterconnectSpec> interconnects;
  std::vector<ExecutionQueueSpec> queues;
  std::string scheduling_policy = "fifo";
  std::string isolation = "process-local";
};

// Parses avant.architecture/v1. The document describes desired architecture,
// not measured capacity; capacity and backend validation happen in compile.
[[nodiscard]] Result<ArchitectureSpec> parse_architecture(
    std::string_view text);

// Serializes a declarative architecture. The output round-trips through
// parse_architecture.
[[nodiscard]] std::string to_json(const ArchitectureSpec& spec);

struct CompiledProcessingUnit {
  std::string id;
  ProcessingUnitKind kind = ProcessingUnitKind::matrix;
  unsigned count = 1;
  std::uint64_t logical_units = 1;
  unsigned threads = 1;
  std::vector<std::string> operations;
  std::vector<std::string> dtypes;
  std::vector<std::string> input_types;
  std::vector<std::string> output_types;
  std::string parallelism;
  std::uint64_t memory_requirement_bytes = 0;
  std::string provenance;
  std::string measurement;
  std::string backend;
  bool executable = false;
  std::vector<std::string> reasons;
  std::string detail;
};

struct CompiledMemorySpace {
  std::string id;
  std::string domain;
  std::string backing;
  std::uint64_t bytes = 0;
  std::size_t alignment = 64;
  bool local = true;
  std::string owner;
  std::string controller;
  std::string provenance;
  bool measured = false;
  bool host_backed = false;
  bool available = false;
  std::string allocator;
  std::string detail;
};

struct CompiledInterconnect {
  std::string id;
  std::string from;
  std::string to;
  std::string mechanism;
  std::string synchronization;
  bool local = true;
  std::uint64_t bandwidth_bytes_per_second = 0;
  std::uint64_t latency_ns = 0;
  bool measured = false;
  bool supported = false;
  std::string detail;
};

struct CompiledQueue {
  std::string id;
  unsigned depth = 1;
  std::string policy;
  bool available = false;
  std::string detail;
};

// A compiled device is a composition of units, memory spaces, interconnects
// and queues. `state=configured` means validation succeeded; it does not mean
// an execution has succeeded. Only execution validation makes it operational.
struct CompiledDevice {
  std::string schema;
  std::string generated_at;
  std::string id;
  std::string kind = "cpu";
  std::string provenance = "physical";
  std::string workload = "general";
  std::string backend;
  std::string execution_class = "cpu";
  std::string executor = "cpu-runtime";
  bool executable = false;
  bool software_emulation = false;
  DeviceState state = DeviceState::configured;
  unsigned worker_threads = 0;
  unsigned logical_cores = 0;
  double effective_cpu_cores = 0.0;
  std::string cpu_limit_source;
  std::string scheduling_policy = "fifo";
  std::string isolation = "process-local";
  std::vector<CompiledProcessingUnit> processing_units;
  std::vector<CompiledMemorySpace> memory_spaces;
  std::vector<CompiledInterconnect> interconnects;
  std::vector<CompiledQueue> queues;
  std::vector<std::string> reasons;
  std::vector<std::string> warnings;
  std::vector<std::string> limitations;
};

// Compiles a declarative architecture into a validated composition. A result
// with executable=false is a rejection report, not an operational device.
[[nodiscard]] Result<CompiledDevice> compile_architecture(
    const ArchitectureSpec& spec);

// Compiles against an already measured host snapshot. Callers that validated
// capacity against a discovery result should pass the same snapshot so a
// second measurement cannot change the backing decision.
[[nodiscard]] Result<CompiledDevice> compile_architecture(
    const ArchitectureSpec& spec, const CpuInfo& cpu);

[[nodiscard]] std::string to_json(const CompiledDevice& device);

class DeviceRegistry {
 public:
  [[nodiscard]] Status register_device(CompiledDevice device);
  // The returned pointer is valid only until the next registry mutation.
  // Concurrent execution should use snapshot().
  [[nodiscard]] const CompiledDevice* find(std::string_view id) const;
  [[nodiscard]] Result<CompiledDevice> snapshot(std::string_view id) const;
  [[nodiscard]] std::vector<CompiledDevice> devices() const;
  [[nodiscard]] Status set_state(std::string_view id, DeviceState state);
  [[nodiscard]] bool erase(std::string_view id);
  [[nodiscard]] std::size_t size() const;

 private:
  mutable std::mutex mutex_;
  std::map<std::string, CompiledDevice, std::less<>> devices_;
};

struct DeviceExecutionRequest {
  std::string operation = "matmul";
  std::string dtype = "uint64";
  unsigned matrix_size = 64;
  // Zero selects the compiled device's worker_threads.
  unsigned threads = 0;
  std::uint64_t timeout_ms = 0;
  std::string queue_id;
};

struct DeviceWorkloadRequest {
  std::string document;
  unsigned threads = 0;
  std::uint64_t timeout_ms = 0;
  std::string queue_id;
  std::string memory_space;
};

// Executes through the compiled device's backend. CPU-backed software GPUs
// are reported as software execution, never as physical GPU acceleration.
[[nodiscard]] Result<ExecutionReport> execute_device(
    const CompiledDevice& device, const DeviceExecutionRequest& request);

// Registry overload: a successful execution moves the device to `available`.
[[nodiscard]] Result<ExecutionReport> execute_device(
    DeviceRegistry& registry, std::string_view device_id,
    const DeviceExecutionRequest& request);

// Executes an avant.workload/v1 operation graph on a compiled composition.
// Each node is routed to a compatible executable processing unit and every
// tensor is allocated through a compiled memory space.
[[nodiscard]] Result<compute::GraphExecutionReport> execute_workload(
    const CompiledDevice& device, const DeviceWorkloadRequest& request);

[[nodiscard]] Result<compute::GraphExecutionReport> execute_workload(
    DeviceRegistry& registry, std::string_view device_id,
    const DeviceWorkloadRequest& request);

struct MemoryTransferReport {
  std::string schema;
  std::string from;
  std::string to;
  std::string link_id;
  std::string mechanism;
  std::string synchronization = "synchronous";
  bool local = true;
  bool measured = false;
  std::uint64_t bytes = 0;
  std::uint64_t duration_ns = 0;
  std::uint64_t duration_us = 0;
  std::uint64_t bandwidth_bytes_per_second = 0;
  std::uint64_t declared_bandwidth_bytes_per_second = 0;
  std::uint64_t declared_latency_ns = 0;
  std::string detail;
  bool verified = false;
};

// Owns the host-backed memory spaces of one compiled device. Only host_ram
// spaces have an allocator; other domains remain explicit boundaries.
class ConstructedMemory {
 public:
  [[nodiscard]] static Result<ConstructedMemory> create(
      const CompiledDevice& device);

  [[nodiscard]] Result<HostAllocation> allocate(
      std::string_view space_id, std::uint64_t bytes,
      std::size_t alignment = 64) const;
  [[nodiscard]] Result<MemoryTransferReport> transfer(
      std::string_view from, std::string_view to, const void* source,
      void* destination, std::uint64_t bytes) const;
  [[nodiscard]] MemoryStats stats(std::string_view space_id) const;
  [[nodiscard]] MemoryStats aggregate_stats() const;
  [[nodiscard]] bool has_space(std::string_view space_id) const;

 private:
  struct SpaceRuntime {
    std::string id;
    std::string domain;
    bool host_backed = false;
    HostMemoryEngine engine;
  };

  [[nodiscard]] const SpaceRuntime* find_space(
      std::string_view space_id) const;
  [[nodiscard]] const CompiledInterconnect* find_link(
      std::string_view from, std::string_view to) const;

  std::vector<SpaceRuntime> spaces_;
  std::vector<CompiledInterconnect> links_;
};

[[nodiscard]] std::string to_json(const MemoryTransferReport& report);

}  // namespace avant
