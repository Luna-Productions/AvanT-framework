// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <atomic>
#include <cstdint>
#include "avant/core/stop.hpp"
#include <string>
#include <utility>
#include <vector>

#include "avant/core/result.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/memory/host_memory.hpp"

namespace avant {

// Maximum square matrix supported by the legacy deterministic cpu-matmul
// runtime and by benchmark graph generation.
inline constexpr unsigned kMaxCpuMatrixSize = 2048;

enum class ExecutionState {
  rejected,
  running,
  completed,
  failed,
  cancelled,
  timed_out,
};

[[nodiscard]] const char* execution_state_name(ExecutionState state) noexcept;

// Process-wide peak RSS in bytes; zero when the platform cannot measure it.
[[nodiscard]] std::uint64_t process_peak_rss_bytes() noexcept;

// Normalized CPU utilization for one execution, bounded to 0..100. Returns zero
// when the timing data is unavailable rather than inventing a measurement.
[[nodiscard]] double execution_thread_utilization_percent(
    std::uint64_t cpu_time_us, std::uint64_t wall_time_us,
    unsigned threads) noexcept;

struct CpuExecutionRequest {
  std::string workload = "cpu-matmul";
  unsigned matrix_size = 128;
  unsigned threads = 1;
  // Zero means "estimate the working set". A non-zero value is validated
  // against the estimate and the effective memory snapshot.
  std::uint64_t ram_bytes = 0;
  // Zero disables the timeout. A non-zero timeout cooperatively stops workers.
  std::uint64_t timeout_ms = 0;
};

struct ExecutionReport {
  std::string schema;
  std::string workload;
  std::string device_id;
  std::string backend;
  std::string provenance;
  // Populated when execution is launched through a compiled artificial device.
  std::string device_kind;
  std::string execution_class;
  std::string queue_id;
  std::string processing_unit;
  std::string memory_space;
  bool software_emulation = false;
  bool succeeded = false;
  ExecutionState state = ExecutionState::rejected;
  std::string termination_reason;
  std::string started_at;
  std::string finished_at;
  unsigned requested_threads = 0;
  unsigned logical_cores = 0;
  double effective_cpu_cores = 0.0;
  std::string cpu_limit_source;
  unsigned matrix_size = 0;
  std::uint64_t working_set_bytes = 0;
  std::uint64_t node_count = 0;
  std::uint64_t checksum = 0;
  std::uint64_t wall_time_us = 0;
  std::uint64_t cpu_time_us = 0;
  double thread_utilization_percent = 0.0;
  std::uint64_t peak_rss_bytes = 0;
  std::uint64_t timeout_ms = 0;
  bool cancelled = false;
  bool timed_out = false;
  bool reservation_acquired = false;
  std::string reservation_scope;
  double reserved_cpu_cores = 0.0;
  std::uint64_t reserved_memory_bytes = 0;
  std::string memory_domain;
  std::uint64_t memory_current_bytes = 0;
  std::uint64_t memory_peak_bytes = 0;
  std::vector<std::string> reasons;
  std::vector<std::string> warnings;
};

// A single-process CPU runtime. It measures the host once at creation, checks
// every request against the effective snapshot, acquires a process-local
// reservation, and releases it on every termination path.
class Runtime {
 public:
  [[nodiscard]] static Result<Runtime> create();

  Runtime(Runtime&& other) noexcept
      : cpu_(std::move(other.cpu_)),
        memory_(std::move(other.memory_)),
        active_(other.active_.load()) {
    other.active_.store(false);
  }
  Runtime& operator=(Runtime&& other) noexcept {
    if (this != &other) {
      cpu_ = std::move(other.cpu_);
      memory_ = std::move(other.memory_);
      active_.store(other.active_.load());
      other.active_.store(false);
    }
    return *this;
  }
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;
  ~Runtime() = default;

  [[nodiscard]] const CpuInfo& capabilities() const noexcept { return cpu_; }
  [[nodiscard]] bool active() const noexcept { return active_.load(); }
  void shutdown() noexcept { active_.store(false); }

  [[nodiscard]] Result<ExecutionReport> execute(
      const CpuExecutionRequest& request) const;
  [[nodiscard]] Result<ExecutionReport> execute(
      const CpuExecutionRequest& request, avant::StopToken token) const;

 private:
  Runtime(CpuInfo cpu, HostMemoryEngine memory)
      : cpu_(std::move(cpu)), memory_(std::move(memory)) {}

  CpuInfo cpu_;
  HostMemoryEngine memory_;
  std::atomic<bool> active_{true};
};

[[nodiscard]] std::string to_json(const ExecutionReport& report);

}  // namespace avant
