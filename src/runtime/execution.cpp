// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/runtime/execution.hpp"

#include <algorithm>
#include <chrono>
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

#include "avant/core/time.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

constexpr unsigned kMaxMatrixSize = 2048;
constexpr std::uint64_t kMatrixCount = 3;
constexpr std::uint64_t kElementBytes = sizeof(std::uint64_t);

std::string escape_json(std::string_view value) {
  std::ostringstream escaped;
  for (const unsigned char character : value) {
    switch (character) {
      case '"':
        escaped << "\\\"";
        break;
      case '\\':
        escaped << "\\\\";
        break;
      case '\b':
        escaped << "\\b";
        break;
      case '\f':
        escaped << "\\f";
        break;
      case '\n':
        escaped << "\\n";
        break;
      case '\r':
        escaped << "\\r";
        break;
      case '\t':
        escaped << "\\t";
        break;
      default:
        if (character < 0x20) {
          constexpr char kHex[] = "0123456789abcdef";
          escaped << "\\u00" << kHex[(character >> 4) & 0x0f]
                  << kHex[character & 0x0f];
        } else {
          escaped << static_cast<char>(character);
        }
        break;
    }
  }
  return escaped.str();
}

std::string json_quote(std::string_view value) {
  return "\"" + escape_json(value) + "\"";
}

void write_string_array(std::ostringstream& out,
                        const std::vector<std::string>& values) {
  out << "[";
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (index != 0) {
      out << ", ";
    }
    out << json_quote(values[index]);
  }
  out << "]";
}

std::uint64_t estimate_working_set(std::uint64_t matrix_size) {
  return kMatrixCount * matrix_size * matrix_size * kElementBytes;
}

std::uint64_t peak_rss_bytes() {
#if defined(__linux__)
  struct rusage usage {};
  if (getrusage(RUSAGE_SELF, &usage) == 0) {
    return static_cast<std::uint64_t>(usage.ru_maxrss) * 1024;
  }
#endif
  return 0;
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

std::uint64_t checksum(const std::vector<std::uint64_t>& matrix) {
  std::uint64_t sum = 0;
  for (const std::uint64_t value : matrix) {
    sum += value;
  }
  return sum;
}

}  // namespace

Result<Runtime> Runtime::create() {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }
  return Runtime(std::move(cpu.value()));
}

Result<ExecutionReport> Runtime::execute(
    const CpuExecutionRequest& request) const {
  if (!active_) {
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
  if (request.matrix_size > kMaxMatrixSize) {
    return Status(StatusCode::invalid_argument,
                  "matrix_size exceeds the supported maximum of " +
                      std::to_string(kMaxMatrixSize));
  }
  if (request.threads == 0) {
    return Status(StatusCode::invalid_argument,
                  "threads must be greater than zero");
  }
  if (request.threads > cpu_.logical_cores) {
    return Status(StatusCode::resource_exhausted,
                  "requested threads exceed the measured logical core count");
  }

  const std::uint64_t size = request.matrix_size;
  const std::uint64_t working_set = estimate_working_set(size);
  if (working_set > cpu_.host_memory.available_bytes) {
    return Status(StatusCode::resource_exhausted,
                  "estimated working set exceeds available host memory");
  }
  if (request.ram_bytes != 0 && request.ram_bytes < working_set) {
    return Status(StatusCode::resource_exhausted,
                  "requested RAM is below the estimated working set");
  }

  ExecutionReport report;
  report.schema = std::string(kExecutionSchema);
  report.workload = request.workload;
  report.requested_threads = request.threads;
  report.logical_cores = cpu_.logical_cores;
  report.matrix_size = request.matrix_size;
  report.working_set_bytes = working_set;
  report.started_at = utc_now_iso8601();
  report.warnings.push_back(
      "Execution is checked against a host capability snapshot; no capacity "
      "reservation is created.");
  report.warnings.push_back(
      "Working set is estimated as three uint64 matrices plus vector overhead.");
  report.warnings.push_back(
      "Thread utilization is measured for this process only; it is not a "
      "hardware telemetry feed.");

  const auto wall_start = std::chrono::steady_clock::now();
  const std::clock_t cpu_start = std::clock();

  std::vector<std::uint64_t> left;
  std::vector<std::uint64_t> right;
  std::vector<std::uint64_t> result;
  try {
    left.resize(static_cast<std::size_t>(size * size));
    right.resize(static_cast<std::size_t>(size * size));
    result.resize(static_cast<std::size_t>(size * size));
  } catch (const std::bad_alloc&) {
    return Status(StatusCode::resource_exhausted,
                  "host allocator could not reserve the working set");
  }

  for (std::uint64_t index = 0; index < size * size; ++index) {
    left[static_cast<std::size_t>(index)] = (index * 17 + 3) % 97;
    right[static_cast<std::size_t>(index)] = (index * 29 + 5) % 89;
  }

  const auto multiply_rows = [&](std::uint64_t begin, std::uint64_t end) {
    for (std::uint64_t row = begin; row < end; ++row) {
      for (std::uint64_t column = 0; column < size; ++column) {
        std::uint64_t sum = 0;
        for (std::uint64_t k = 0; k < size; ++k) {
          sum += left[static_cast<std::size_t>(row * size + k)] *
                 right[static_cast<std::size_t>(k * size + column)];
        }
        result[static_cast<std::size_t>(row * size + column)] = sum;
      }
    }
  };

  const std::uint64_t rows_per_thread =
      (size + request.threads - 1) / request.threads;
  std::vector<std::thread> workers;
  workers.reserve(request.threads);
  try {
    for (unsigned thread = 0; thread < request.threads; ++thread) {
      const std::uint64_t begin =
          static_cast<std::uint64_t>(thread) * rows_per_thread;
      const std::uint64_t end = std::min(size, begin + rows_per_thread);
      if (begin < end) {
        workers.emplace_back(multiply_rows, begin, end);
      }
    }
  } catch (const std::system_error&) {
    for (auto& worker : workers) {
      worker.join();
    }
    return Status(StatusCode::resource_exhausted,
                  "host could not create the requested worker threads");
  }
  for (auto& worker : workers) {
    worker.join();
  }

  const std::clock_t cpu_finish = std::clock();
  const auto wall_finish = std::chrono::steady_clock::now();
  const auto wall_us = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(wall_finish -
                                                            wall_start)
          .count());
  const std::uint64_t cpu_us = cpu_time_us(cpu_start, cpu_finish);
  const double utilization =
      wall_us == 0
          ? 0.0
          : std::min(100.0, (static_cast<double>(cpu_us) /
                             (static_cast<double>(wall_us) *
                              static_cast<double>(request.threads))) *
                                100.0);

  report.succeeded = true;
  report.finished_at = utc_now_iso8601();
  report.checksum = checksum(result);
  report.wall_time_us = wall_us;
  report.cpu_time_us = cpu_us;
  report.thread_utilization_percent = utilization;
  report.peak_rss_bytes = peak_rss_bytes();
  report.reasons.push_back(
      "CPU matrix multiplication completed and produced a deterministic "
      "checksum.");
  return report;
}

std::string to_json(const ExecutionReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json_quote(report.schema) << ",\n";
  out << "  \"workload\": " << json_quote(report.workload) << ",\n";
  out << "  \"succeeded\": " << (report.succeeded ? "true" : "false") << ",\n";
  out << "  \"started_at\": " << json_quote(report.started_at) << ",\n";
  out << "  \"finished_at\": " << json_quote(report.finished_at) << ",\n";
  out << "  \"requested_threads\": " << report.requested_threads << ",\n";
  out << "  \"logical_cores\": " << report.logical_cores << ",\n";
  out << "  \"matrix_size\": " << report.matrix_size << ",\n";
  out << "  \"working_set_bytes\": " << report.working_set_bytes << ",\n";
  out << "  \"checksum\": " << report.checksum << ",\n";
  out << "  \"wall_time_us\": " << report.wall_time_us << ",\n";
  out << "  \"cpu_time_us\": " << report.cpu_time_us << ",\n";
  out << "  \"thread_utilization_percent\": "
      << report.thread_utilization_percent << ",\n";
  out << "  \"peak_rss_bytes\": " << report.peak_rss_bytes << ",\n";
  out << "  \"reasons\": ";
  write_string_array(out, report.reasons);
  out << ",\n";
  out << "  \"warnings\": ";
  write_string_array(out, report.warnings);
  out << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
