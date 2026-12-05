// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "avant/core/result.hpp"
#include "avant/hardware/cpu.hpp"

namespace avant {

struct CpuExecutionRequest {
  std::string workload = "cpu-matmul";
  unsigned matrix_size = 128;
  unsigned threads = 1;
  // Zero means "estimate the working set". A non-zero value is validated
  // against the estimate and the measured host memory snapshot.
  std::uint64_t ram_bytes = 0;
};

struct ExecutionReport {
  std::string schema;
  std::string workload;
  bool succeeded = false;
  std::string started_at;
  std::string finished_at;
  unsigned requested_threads = 0;
  unsigned logical_cores = 0;
  unsigned matrix_size = 0;
  std::uint64_t working_set_bytes = 0;
  std::uint64_t checksum = 0;
  std::uint64_t wall_time_us = 0;
  std::uint64_t cpu_time_us = 0;
  double thread_utilization_percent = 0.0;
  std::uint64_t peak_rss_bytes = 0;
  std::vector<std::string> reasons;
  std::vector<std::string> warnings;
};

// A single-process CPU runtime. It measures the host once at creation, checks
// every request against that snapshot, and reports measured execution data.
// It does not reserve capacity and it does not execute GPU work.
class Runtime {
 public:
  [[nodiscard]] static Result<Runtime> create();

  Runtime(Runtime&&) noexcept = default;
  Runtime& operator=(Runtime&&) noexcept = default;
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;
  ~Runtime() = default;

  [[nodiscard]] const CpuInfo& capabilities() const noexcept { return cpu_; }
  [[nodiscard]] bool active() const noexcept { return active_; }
  void shutdown() noexcept { active_ = false; }

  [[nodiscard]] Result<ExecutionReport> execute(
      const CpuExecutionRequest& request) const;

 private:
  explicit Runtime(CpuInfo cpu) : cpu_(std::move(cpu)) {}

  CpuInfo cpu_;
  bool active_ = true;
};

[[nodiscard]] std::string to_json(const ExecutionReport& report);

}  // namespace avant
