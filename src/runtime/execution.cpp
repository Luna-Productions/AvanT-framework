// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/runtime/execution.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <limits>
#include <new>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#if defined(__linux__)
#include <sys/resource.h>
#endif

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/runtime/reservation.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

constexpr std::uint64_t kMatrixCount = 3;
constexpr std::uint64_t kElementBytes = sizeof(std::uint64_t);
constexpr std::size_t kAlignment = 64;

std::uint64_t estimate_working_set(std::uint64_t matrix_size) {
  return kMatrixCount * matrix_size * matrix_size * kElementBytes;
}

std::uint64_t cpu_time_us(std::clock_t start, std::clock_t finish) {
  if (start == static_cast<std::clock_t>(-1) ||
      finish == static_cast<std::clock_t>(-1) || finish < start) {
    return 0;
  }
  const double seconds =
      static_cast<double>(finish - start) / static_cast<double>(CLOCKS_PER_SEC);
  return static_cast<std::uint64_t>(seconds * 1'000'000.0);
}

std::uint64_t checksum(const std::uint64_t* matrix, std::uint64_t count) {
  std::uint64_t sum = 0;
  for (std::uint64_t index = 0; index < count; ++index) {
    sum += matrix[index];
  }
  return sum;
}

std::uint64_t effective_memory_bytes(const HostMemory& memory) {
  return memory.available_known ? memory.effective_available_bytes : 0;
}

}  // namespace

const char* execution_state_name(ExecutionState state) noexcept {
  switch (state) {
    case ExecutionState::rejected:
      return "rejected";
    case ExecutionState::running:
      return "running";
    case ExecutionState::completed:
      return "completed";
    case ExecutionState::failed:
      return "failed";
    case ExecutionState::cancelled:
      return "cancelled";
    case ExecutionState::timed_out:
      return "timed_out";
  }
  return "unknown";
}

std::uint64_t process_peak_rss_bytes() noexcept {
#if defined(__linux__)
  struct rusage usage {};
  if (getrusage(RUSAGE_SELF, &usage) == 0) {
    return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;
  }
#endif
  return 0;
}

double execution_thread_utilization_percent(std::uint64_t cpu_time_us,
                                            std::uint64_t wall_time_us,
                                            unsigned threads) noexcept {
  if (wall_time_us == 0 || threads == 0) {
    return 0.0;
  }
  return std::min(
      100.0,
      (static_cast<double>(cpu_time_us) /
       (static_cast<double>(wall_time_us) * static_cast<double>(threads))) *
          100.0);
}

Result<Runtime> Runtime::create() {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }
  const std::uint64_t limit = effective_memory_bytes(cpu.value().host_memory);
  if (limit == 0) {
    return Status(StatusCode::unavailable,
                  "effective host memory is unknown or zero; runtime cannot "
                  "account allocations safely");
  }
  auto memory = HostMemoryEngine::create(limit);
  if (!memory.ok()) {
    return memory.status();
  }
  return Runtime(std::move(cpu.value()), std::move(memory.value()));
}

Result<ExecutionReport> Runtime::execute(
    const CpuExecutionRequest& request) const {
  return execute(request, avant::StopToken{});
}

Result<ExecutionReport> Runtime::execute(
    const CpuExecutionRequest& request, avant::StopToken token) const {
  if (!active_.load()) {
    return Status(StatusCode::unavailable, "runtime has been shut down");
  }
  if (request.workload != "cpu-matmul") {
    return Status(StatusCode::unsupported,
                  "only the cpu-matmul workload is implemented");
  }
  if (request.matrix_size < 2) {
    return Status(StatusCode::invalid_argument,
                  "matrix_size must be at least 2");
  }
  if (request.matrix_size > kMaxCpuMatrixSize) {
    return Status(StatusCode::invalid_argument,
                  "matrix_size exceeds the supported maximum of " +
                      std::to_string(kMaxCpuMatrixSize));
  }
  if (request.threads == 0) {
    return Status(StatusCode::invalid_argument,
                  "threads must be greater than zero");
  }
  if (request.timeout_ms >
      static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
    return Status(StatusCode::invalid_argument,
                  "timeout_ms exceeds the supported duration range");
  }

  const double effective_cores = effective_cpu_cores(cpu_);
  if (!std::isfinite(effective_cores) || effective_cores <= 0.0) {
    return Status(StatusCode::resource_exhausted,
                  "effective CPU capacity is zero or unknown for this process");
  }
  const double thread_capacity = std::max(1.0, std::floor(effective_cores));
  const unsigned thread_limit =
      thread_capacity >= static_cast<double>(std::numeric_limits<unsigned>::max())
          ? std::numeric_limits<unsigned>::max()
          : static_cast<unsigned>(thread_capacity);
  if (request.threads > thread_limit) {
    return Status(
        StatusCode::resource_exhausted,
        "requested threads exceed the effective CPU capacity of " +
            std::to_string(effective_cores) + " core(s)");
  }

  const std::uint64_t size = request.matrix_size;
  const std::uint64_t matrix_bytes = size * size * kElementBytes;
  const std::uint64_t working_set = estimate_working_set(size);
  const std::uint64_t memory_available =
      effective_memory_bytes(cpu_.host_memory);
  if (memory_available == 0) {
    return Status(StatusCode::resource_exhausted,
                  "effective host memory availability is unknown or zero");
  }
  if (working_set > memory_available) {
    return Status(StatusCode::resource_exhausted,
                  "estimated working set exceeds effective host memory");
  }
  if (request.ram_bytes != 0 && request.ram_bytes < working_set) {
    return Status(StatusCode::resource_exhausted,
                  "requested RAM is below the estimated working set");
  }
  const std::uint64_t reservation_memory =
      request.ram_bytes == 0 ? working_set : request.ram_bytes;
  if (reservation_memory > memory_available) {
    return Status(StatusCode::resource_exhausted,
                  "requested RAM exceeds effective host memory");
  }

  const double reservation_cpu = std::min(
      static_cast<double>(request.threads), effective_cores);
  auto reservation = ReservationBook::process_wide().acquire(
      reservation_cpu, reservation_memory, effective_cores, memory_available);
  if (!reservation.ok()) {
    return reservation.status();
  }

  ExecutionReport report;
  report.schema = std::string(kExecutionSchema);
  report.workload = request.workload;
  report.device_id = "cpu:0";
  report.backend = "cpu-matmul";
  report.provenance = "physical";
  report.device_kind = "cpu";
  report.execution_class = "cpu";
  report.state = ExecutionState::running;
  report.requested_threads = request.threads;
  report.logical_cores = cpu_.logical_cores;
  report.effective_cpu_cores = effective_cores;
  report.cpu_limit_source = cpu_.cpu_limit_source;
  report.matrix_size = request.matrix_size;
  report.node_count = 1;
  report.working_set_bytes = working_set;
  report.timeout_ms = request.timeout_ms;
  report.started_at = utc_now_iso8601();
  report.reservation_acquired = true;
  report.reservation_scope = ReservationLease::scope();
  report.reserved_cpu_cores = reservation.value().cpu_cores();
  report.reserved_memory_bytes = reservation.value().memory_bytes();
  report.memory_domain = std::string(memory_domain_name(memory_.domain()));
  report.warnings.push_back(
      "Execution is checked against an effective capability snapshot; the "
      "reservation is process-local and is not machine-wide.");
  report.warnings.push_back(
      "Working set is estimated as three uint64 matrices plus alignment overhead.");
  report.warnings.push_back(
      "Thread utilization is measured for this process only; it is not a "
      "hardware telemetry feed.");

  const auto wall_start = std::chrono::steady_clock::now();
  const std::clock_t cpu_start = std::clock();

  auto left = memory_.allocate(matrix_bytes, kAlignment);
  if (!left.ok()) {
    return left.status();
  }
  auto right = memory_.allocate(matrix_bytes, kAlignment);
  if (!right.ok()) {
    return right.status();
  }
  auto result = memory_.allocate(matrix_bytes, kAlignment);
  if (!result.ok()) {
    return result.status();
  }

  auto* left_values = left.value().as<std::uint64_t>();
  auto* right_values = right.value().as<std::uint64_t>();
  auto* result_values = result.value().as<std::uint64_t>();

  avant::StopSource internal;
  std::atomic<bool> timeout_fired{false};
  auto external_callback = avant::make_stop_callback(
      token, [&internal] { internal.request_stop(); });
  avant::JThread timer;
  if (request.timeout_ms > 0) {
    try {
      timer = avant::JThread(
          [&internal, &timeout_fired, request](avant::StopToken stop) {
            const auto deadline = std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(request.timeout_ms);
            while (!stop.stop_requested()) {
              if (std::chrono::steady_clock::now() >= deadline) {
                timeout_fired.store(true);
                internal.request_stop();
                return;
              }
              std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
          });
    } catch (const std::bad_alloc&) {
      internal.request_stop();
      return Status(StatusCode::resource_exhausted,
                    "host could not allocate the timeout thread");
    } catch (const std::system_error&) {
      internal.request_stop();
      return Status(StatusCode::resource_exhausted,
                    "host could not create the timeout thread");
    }
  }

  const std::uint64_t element_count = size * size;
  for (std::uint64_t index = 0; index < element_count; ++index) {
    if (internal.stop_requested()) {
      break;
    }
    left_values[index] = (index * 17 + 3) % 97;
    right_values[index] = (index * 29 + 5) % 89;
  }

  const avant::StopToken worker_token = internal.get_token();
  const auto multiply_rows = [&](std::uint64_t begin, std::uint64_t end) {
    for (std::uint64_t row = begin; row < end; ++row) {
      if (worker_token.stop_requested()) {
        return;
      }
      std::uint64_t* output_row = result_values + row * size;
      std::fill(output_row, output_row + size, std::uint64_t{0});
      for (std::uint64_t k = 0; k < size; ++k) {
        if ((k & 0x3F) == 0 && worker_token.stop_requested()) {
          return;
        }
        const std::uint64_t factor = left_values[row * size + k];
        const std::uint64_t* right_row = right_values + k * size;
        for (std::uint64_t column = 0; column < size; ++column) {
          output_row[column] += factor * right_row[column];
        }
      }
    }
  };

  const std::uint64_t rows_per_thread =
      (size + request.threads - 1) / request.threads;
  std::vector<std::thread> workers;
  try {
    workers.reserve(request.threads);
    for (unsigned thread = 0; thread < request.threads; ++thread) {
      const std::uint64_t begin =
          static_cast<std::uint64_t>(thread) * rows_per_thread;
      const std::uint64_t end = std::min(size, begin + rows_per_thread);
      if (begin < end) {
        workers.emplace_back(multiply_rows, begin, end);
      }
    }
  } catch (const std::bad_alloc&) {
    internal.request_stop();
    for (auto& worker : workers) {
      worker.join();
    }
    return Status(StatusCode::resource_exhausted,
                  "host could not allocate worker bookkeeping");
  } catch (const std::system_error&) {
    internal.request_stop();
    for (auto& worker : workers) {
      worker.join();
    }
    return Status(StatusCode::resource_exhausted,
                  "host could not create the requested worker threads");
  }
  for (auto& worker : workers) {
    worker.join();
  }
  if (timer.joinable()) {
    timer.request_stop();
    timer.join();
  }

  const std::clock_t cpu_finish = std::clock();
  const auto wall_finish = std::chrono::steady_clock::now();
  const auto wall_us = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(wall_finish -
                                                            wall_start)
          .count());
  const std::uint64_t cpu_us = cpu_time_us(cpu_start, cpu_finish);
  const double utilization = execution_thread_utilization_percent(
      cpu_us, wall_us, request.threads);

  const MemoryStats stats = memory_.stats();
  report.memory_current_bytes = stats.current_bytes;
  report.memory_peak_bytes = stats.peak_bytes;
  report.wall_time_us = wall_us;
  report.cpu_time_us = cpu_us;
  report.thread_utilization_percent = utilization;
  report.peak_rss_bytes = process_peak_rss_bytes();
  report.finished_at = utc_now_iso8601();

  if (internal.stop_requested()) {
    report.succeeded = false;
    report.timed_out = timeout_fired.load();
    report.cancelled = !report.timed_out;
    report.state = report.timed_out ? ExecutionState::timed_out
                                    : ExecutionState::cancelled;
    report.termination_reason = report.timed_out ? "timeout" : "cancellation";
    report.reasons.push_back(
        report.timed_out
            ? "Execution stopped cooperatively after the configured timeout."
            : "Execution stopped cooperatively after a cancellation request.");
    return report;
  }

  report.succeeded = true;
  report.state = ExecutionState::completed;
  report.termination_reason = "completed";
  report.checksum = checksum(result_values, element_count);
  report.reasons.push_back(
      "CPU matrix multiplication completed and produced a deterministic "
      "checksum.");
  return report;
}

std::string to_json(const ExecutionReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"workload\": " << json::quote(report.workload) << ",\n";
  out << "  \"device_id\": " << json::quote(report.device_id) << ",\n";
  out << "  \"backend\": " << json::quote(report.backend) << ",\n";
  out << "  \"provenance\": " << json::quote(report.provenance) << ",\n";
  out << "  \"device_kind\": " << json::quote(report.device_kind) << ",\n";
  out << "  \"execution_class\": " << json::quote(report.execution_class)
      << ",\n";
  out << "  \"queue_id\": ";
  if (report.queue_id.empty()) {
    out << "null";
  } else {
    out << json::quote(report.queue_id);
  }
  out << ",\n";
  out << "  \"processing_unit\": ";
  if (report.processing_unit.empty()) {
    out << "null";
  } else {
    out << json::quote(report.processing_unit);
  }
  out << ",\n";
  out << "  \"memory_space\": ";
  if (report.memory_space.empty()) {
    out << "null";
  } else {
    out << json::quote(report.memory_space);
  }
  out << ",\n";
  out << "  \"software_emulation\": "
      << (report.software_emulation ? "true" : "false") << ",\n";
  out << "  \"succeeded\": " << (report.succeeded ? "true" : "false") << ",\n";
  out << "  \"state\": " << json::quote(execution_state_name(report.state))
      << ",\n";
  out << "  \"termination_reason\": "
      << json::quote(report.termination_reason) << ",\n";
  out << "  \"started_at\": " << json::quote(report.started_at) << ",\n";
  out << "  \"finished_at\": " << json::quote(report.finished_at) << ",\n";
  out << "  \"requested_threads\": " << report.requested_threads << ",\n";
  out << "  \"logical_cores\": " << report.logical_cores << ",\n";
  out << "  \"effective_cpu_cores\": " << report.effective_cpu_cores << ",\n";
  out << "  \"cpu_limit_source\": " << json::quote(report.cpu_limit_source)
      << ",\n";
  out << "  \"matrix_size\": " << report.matrix_size << ",\n";
  out << "  \"working_set_bytes\": " << report.working_set_bytes << ",\n";
  out << "  \"node_count\": " << report.node_count << ",\n";
  out << "  \"checksum\": " << report.checksum << ",\n";
  out << "  \"wall_time_us\": " << report.wall_time_us << ",\n";
  out << "  \"cpu_time_us\": " << report.cpu_time_us << ",\n";
  out << "  \"thread_utilization_percent\": "
      << report.thread_utilization_percent << ",\n";
  out << "  \"peak_rss_bytes\": " << report.peak_rss_bytes << ",\n";
  out << "  \"timeout_ms\": " << report.timeout_ms << ",\n";
  out << "  \"cancelled\": " << (report.cancelled ? "true" : "false") << ",\n";
  out << "  \"timed_out\": " << (report.timed_out ? "true" : "false") << ",\n";
  out << "  \"reservation\": {\n";
  out << "    \"acquired\": " << (report.reservation_acquired ? "true" : "false")
      << ",\n";
  out << "    \"scope\": " << json::quote(report.reservation_scope) << ",\n";
  out << "    \"cpu_cores\": " << report.reserved_cpu_cores << ",\n";
  out << "    \"memory_bytes\": " << report.reserved_memory_bytes << "\n";
  out << "  },\n";
  out << "  \"memory\": {\n";
  out << "    \"domain\": " << json::quote(report.memory_domain) << ",\n";
  out << "    \"current_bytes\": " << report.memory_current_bytes << ",\n";
  out << "    \"peak_bytes\": " << report.memory_peak_bytes << "\n";
  out << "  },\n";
  out << "  \"reasons\": " << json::array(report.reasons) << ",\n";
  out << "  \"warnings\": " << json::array(report.warnings) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
