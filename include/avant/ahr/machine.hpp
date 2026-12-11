// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "avant/construction/construction.hpp"
#include "avant/core/result.hpp"
#include "avant/hardware/cpu.hpp"

// AHNR (Artificial Hardware, Not Real) is the artificial-hardware model of
// AvanT. It describes the machine an external consumer asks for, validates it
// against measured host capacity, and builds an executable composition through
// the existing construction engine. It does not create physical hardware.
namespace avant::ahr {

// Allocation policy for configured capacity that the host cannot back.
enum class OvercommitMode { reject, allow };

struct OvercommitPolicy {
  OvercommitMode mode = OvercommitMode::reject;
  // When mode is allow, configured capacity may not exceed
  // floor(backing capacity * max_ratio).
  double max_ratio = 1.0;
};

struct CpuUnitSpec {
  std::string id = "cpu:0";
  std::string kind = "matrix";
  // Number of identical artificial units represented by this group. This is
  // logical quantity, not a thread count: one group of one million units still
  // uses only `threads` worker threads.
  std::uint64_t logical_units = 1;
  // Guest-visible virtual processors per logical unit. This is artificial
  // capacity and may exceed the number of physical cores.
  unsigned vcpus = 1;
  // Worker threads the execution backend may actually use for the whole group.
  // The engine caps the total against measured effective CPU capacity.
  unsigned threads = 1;
  std::vector<std::string> operations = {"matmul"};
  std::vector<std::string> dtypes = {"uint64"};
  // Memory required per logical unit. The engine multiplies this by
  // logical_units when checking backed memory.
  std::uint64_t memory_bytes = 0;
};

struct MemorySpaceSpec {
  std::string id = "ram:0";
  std::string domain = "host_ram";
  std::uint64_t bytes = 0;
  std::size_t alignment = 64;
  bool local = true;
  // "declared", "software" or "emulated". Artificial spaces are never
  // reported as measured physical memory.
  std::string provenance = "declared";
};

struct GpuSpec {
  bool enabled = false;
  std::string id = "gpu:0";
  // Number of identical artificial GPUs represented by this group. Only the
  // declared logical quantity scales; execution remains host-backed software.
  std::uint64_t logical_units = 1;
  // Only "software" is implemented. Physical accelerator backends are
  // rejected rather than mapped onto the CPU silently.
  std::string backend = "software";
  // VRAM per logical GPU.
  std::uint64_t vram_bytes = 0;
  // Compute units per logical GPU.
  unsigned compute_units = 1;
  // Worker threads for the whole group.
  unsigned threads = 1;
  std::vector<std::string> operations = {"matmul"};
  std::vector<std::string> dtypes = {"uint64"};
};

struct StorageSpec {
  std::string id;
  std::string kind = "nvme";
  std::uint64_t bytes = 0;
  // "none" is declarative only. "host_file" has no implemented backing.
  std::string backing = "none";
  bool required = false;
  std::string provenance = "declared";
};

struct InterconnectSpec {
  std::string id;
  std::string from;
  std::string to;
  std::string mechanism = "host_memcpy";
  std::string synchronization = "synchronous";
  bool local = true;
};

struct QueueSpec {
  std::string id = "queue:0";
  unsigned depth = 1;
  std::string policy = "fifo";
};

struct MachineSpec {
  std::string schema = "avant.ahr/v1";
  std::string id = "ahr:0";
  // "cpu", "software_gpu" or "heterogeneous". The physical "gpu" kind is
  // rejected during build.
  std::string kind = "cpu";
  // "auto", "cpu", "cpu-kernel" or "cpu-matmul".
  std::string backend = "auto";
  std::string workload = "general";
  std::string scheduling_policy = "fifo";
  std::string isolation = "process-local";
  OvercommitPolicy overcommit;
  std::vector<CpuUnitSpec> cpu_units;
  std::vector<MemorySpaceSpec> memory_spaces;
  GpuSpec gpu;
  std::vector<StorageSpec> storage;
  std::vector<InterconnectSpec> interconnects;
  std::vector<QueueSpec> queues;
};

// Parses avant.ahr/v1. The parser validates document shape and value ranges;
// capacity and backend validation happen in validate_machine_spec() and
// build_machine().
[[nodiscard]] Result<MachineSpec> parse_machine_spec(std::string_view text);

[[nodiscard]] std::string to_json(const MachineSpec& spec);

// The four capacity concepts are reported separately and never merged.
struct HostCapacity {
  unsigned logical_cores = 0;
  unsigned affinity_cores = 0;
  double effective_cores = 0.0;
  std::uint64_t memory_total_bytes = 0;
  std::uint64_t memory_available_bytes = 0;
};

struct ArtificialCapacity {
  // Logical quantity. These values are not backed-resource counts.
  std::uint64_t logical_units = 0;
  std::uint64_t gpu_units = 0;
  std::uint64_t vcpus = 0;
  unsigned requested_worker_threads = 0;
  std::uint64_t memory_bytes = 0;
  std::uint64_t vram_bytes = 0;
  std::uint64_t storage_bytes = 0;
};

struct BackedCapacity {
  unsigned worker_threads = 0;
  std::uint64_t memory_bytes = 0;
  std::uint64_t vram_bytes = 0;
  std::uint64_t allocated_memory_bytes = 0;
  std::uint64_t available_memory_bytes = 0;
};

struct UnavailableCapacity {
  unsigned worker_threads = 0;
  std::uint64_t memory_bytes = 0;
  std::uint64_t vram_bytes = 0;
  std::uint64_t storage_bytes = 0;
};

struct ExecutionCapacity {
  std::string backend;
  std::string execution_class;
  bool available = false;
  bool software_emulation = false;
};

struct CapacityReport {
  std::string schema;
  HostCapacity host;
  ArtificialCapacity artificial;
  BackedCapacity backed;
  UnavailableCapacity unavailable;
  ExecutionCapacity execution;
  bool overcommit_enabled = false;
  double overcommit_ratio = 1.0;
  std::string overcommit_policy;
};

struct ValidationIssue {
  std::string code;
  std::string field;
  std::string message;
};

struct ValidationReport {
  std::string schema;
  std::string generated_at;
  std::string machine_id;
  bool valid = false;
  std::vector<ValidationIssue> errors;
  std::vector<ValidationIssue> warnings;
  CapacityReport capacity;
  std::vector<std::string> limitations;
};

// Validates a parsed specification against the measured host. The report
// always distinguishes configured, backed and unavailable capacity.
[[nodiscard]] Result<ValidationReport> validate_machine_spec(
    const MachineSpec& spec);

// Deterministic host-snapshot variant used by tests and by callers that
// already measured the host. Production callers should use the overload above.
[[nodiscard]] Result<ValidationReport> validate_machine_spec(
    const MachineSpec& spec, const CpuInfo& cpu);

struct MachineBuildResult {
  std::string schema;
  std::string generated_at;
  bool accepted = false;
  MachineSpec spec;
  ValidationReport validation;
  // The compiled composition. It is only executable when accepted is true and
  // device.executable is true.
  CompiledDevice device;
  std::vector<std::string> limitations;
};

// Builds an AHNR machine. A rejected specification returns an ok Result whose
// accepted field is false and whose validation report explains why. Host
// discovery failure is returned as a failed Status.
[[nodiscard]] Result<MachineBuildResult> build_machine(const MachineSpec& spec);

[[nodiscard]] std::string to_json(const CapacityReport& capacity);
[[nodiscard]] std::string to_json(const ValidationReport& report);
[[nodiscard]] std::string to_json(const MachineBuildResult& result);

// Parses an execution request document:
// {"operation":"matmul","dtype":"uint64","matrix_size":32,"threads":1,
//  "timeout_ms":0,"queue_id":"queue:0"}.
[[nodiscard]] Result<DeviceExecutionRequest> parse_execution_request(
    std::string_view text);

// Executes one operation on an accepted machine. The execution report carries
// the measured performance and the machine provenance.
[[nodiscard]] Result<ExecutionReport> execute_machine(
    const MachineBuildResult& machine, const DeviceExecutionRequest& request);

[[nodiscard]] const char* overcommit_mode_name(OvercommitMode mode) noexcept;

}  // namespace avant::ahr
