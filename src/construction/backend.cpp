// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/construction/backend.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avant/compute/graph.hpp"
#include "avant/compute/operations.hpp"
#include "avant/memory/host_memory.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

class CpuMatmulBackend final : public ExecutionBackend {
 public:
  static Result<std::unique_ptr<CpuMatmulBackend>> create(
      std::string id = "cpu-matmul") {
    auto runtime = Runtime::create();
    if (!runtime.ok()) {
      return runtime.status();
    }
    return std::unique_ptr<CpuMatmulBackend>(
        new CpuMatmulBackend(std::move(runtime.value()), std::move(id)));
  }

  [[nodiscard]] std::string_view id() const noexcept override {
    return id_;
  }
  [[nodiscard]] std::string_view execution_class() const noexcept override {
    return "cpu";
  }
  [[nodiscard]] bool available() const noexcept override { return true; }

  [[nodiscard]] BackendDescriptor descriptor() const override {
    std::vector<std::string> supported = {"matmul"};
    if (id_ == "cpu-kernel") {
      supported.clear();
      for (const auto& operation : compute::operation_catalog()) {
        supported.push_back(operation.id);
      }
    }
    return {.id = id_,
            .status = "available",
            .available = true,
            .operations = std::move(supported),
            .memory_domains = {"host_ram", "tensor_memory", "shared_memory",
                               "unified_memory"},
            .detail =
                id_ == "cpu-kernel"
                    ? "Host CPU tensor kernels for implemented operations. "
                      "This is software execution on a CPU, not GPU "
                      "acceleration."
                    : "Host CPU execution through the deterministic "
                      "cpu-matmul runtime. This is software execution on a "
                      "CPU, not GPU acceleration."};
  }

  [[nodiscard]] Result<ExecutionReport> execute(
      const BackendExecutionRequest& request) const override {
    if (id_ == "cpu-kernel") {
      return execute_tensor(request);
    }
    if (request.operation != "matmul") {
      return Status(StatusCode::unsupported,
                    "cpu-matmul backend does not implement operation '" +
                        request.operation + "'");
    }
    if (request.dtype != "uint64") {
      return Status(StatusCode::unsupported,
                    "cpu-matmul backend supports uint64 only, not '" +
                        request.dtype + "'");
    }
    CpuExecutionRequest cpu_request;
    cpu_request.workload = std::string(kCpuMatmulWorkload);
    cpu_request.matrix_size = request.matrix_size;
    cpu_request.threads = request.threads;
    cpu_request.timeout_ms = request.timeout_ms;
    cpu_request.ram_bytes = request.ram_bytes;
    auto report = runtime_.execute(cpu_request);
    if (!report.ok()) {
      return report.status();
    }
    report.value().device_id = "cpu:0";
    report.value().backend = id_;
    report.value().provenance = "physical";
    report.value().execution_class = "cpu";
    report.value().device_kind = "cpu";
    return report;
  }

  Result<ExecutionReport> execute_tensor(
      const BackendExecutionRequest& request) const {
    const CpuInfo& cpu = runtime_.capabilities();
    const double effective_cores =
        cpu.effective_cores > 0.0 || cpu.cpu_quota_limited
            ? cpu.effective_cores
            : static_cast<double>(cpu.logical_cores);
    if (!std::isfinite(effective_cores) || effective_cores <= 0.0) {
      return Status(StatusCode::resource_exhausted,
                    "effective CPU capacity is zero or unknown for this "
                    "process");
    }
    const double thread_capacity = std::max(1.0, std::floor(effective_cores));
    const unsigned thread_limit =
        thread_capacity >=
                static_cast<double>(std::numeric_limits<unsigned>::max())
            ? std::numeric_limits<unsigned>::max()
            : static_cast<unsigned>(thread_capacity);
    const unsigned threads = request.threads == 0 ? 1 : request.threads;
    if (threads > thread_limit) {
      return Status(StatusCode::resource_exhausted,
                    "requested " + std::to_string(threads) +
                        " thread(s), but only " +
                        std::to_string(effective_cores) +
                        " effective CPU core(s) are measured");
    }
    const std::uint64_t available =
        cpu.host_memory.available_known
            ? cpu.host_memory.effective_available_bytes
            : 0;
    if (available == 0) {
      return Status(StatusCode::unavailable,
                    "effective host memory availability is unknown or zero");
    }
    const std::uint64_t capacity =
        request.ram_bytes == 0 ? available : request.ram_bytes;
    if (capacity > available) {
      return Status(StatusCode::resource_exhausted,
                    "requested memory exceeds measured effective host "
                    "availability");
    }
    auto graph = compute::make_benchmark_graph(request.operation, request.dtype,
                                               request.matrix_size);
    if (!graph.ok()) {
      return graph.status();
    }
    auto memory = HostMemoryEngine::create(capacity);
    if (!memory.ok()) {
      return memory.status();
    }
    compute::GraphExecutionContext context;
    context.device_id = "cpu:0";
    context.device_kind = "cpu";
    context.backend = id_;
    context.provenance = "physical";
    context.execution_class = "cpu";
    context.queue_id = "queue:0";
    context.memory_space = "host:0";
    context.threads = threads;
    context.timeout_ms = request.timeout_ms;
    context.allocate = [&memory](std::uint64_t bytes) {
      return memory.value().allocate(bytes);
    };
    context.memory_stats = [&memory] { return memory.value().stats(); };
    context.select_unit = [this](std::string_view, compute::DType) {
      return compute::UnitRoute{"cpu:0", id_};
    };
    auto graph_report = compute::execute_graph(graph.value(), context);
    if (!graph_report.ok()) {
      return graph_report.status();
    }
    const auto& source = graph_report.value();
    ExecutionReport report;
    report.schema = std::string(kExecutionSchema);
    report.workload = request.operation;
    report.device_id = "cpu:0";
    report.backend = id_;
    report.provenance = "physical";
    report.execution_class = "cpu";
    report.device_kind = "cpu";
    report.queue_id = context.queue_id;
    report.memory_space = context.memory_space;
    report.succeeded = source.succeeded;
    report.state = source.state;
    report.termination_reason = source.termination_reason;
    report.started_at = source.started_at;
    report.finished_at = source.finished_at;
    report.requested_threads = source.threads;
    report.logical_cores = cpu.logical_cores;
    report.effective_cpu_cores = effective_cores;
    report.cpu_limit_source = cpu.cpu_limit_source;
    report.matrix_size = request.matrix_size;
    report.working_set_bytes = source.memory_peak_bytes;
    report.node_count = source.node_count;
    report.memory_current_bytes = source.memory_current_bytes;
    report.memory_peak_bytes = source.memory_peak_bytes;
    report.wall_time_us = source.wall_time_us;
    report.cpu_time_us = source.cpu_time_us;
    report.thread_utilization_percent = execution_thread_utilization_percent(
        source.cpu_time_us, source.wall_time_us, source.threads);
    report.peak_rss_bytes = process_peak_rss_bytes();
    report.memory_domain = "host_ram";
    report.timeout_ms = source.timeout_ms;
    report.timed_out = source.state == ExecutionState::timed_out;
    report.cancelled = source.state == ExecutionState::cancelled;
    report.reasons = source.reasons;
    report.warnings = source.warnings;
    report.warnings.push_back(
        "Tensor graph execution is CPU-hosted and advisory: it does not "
        "acquire a process-local reservation. The reservation fields remain "
        "false.");
    for (const auto& output : source.outputs) {
      report.checksum += output.checksum;
    }
    report.processing_unit = "cpu:0";
    return report;
  }

 private:
  CpuMatmulBackend(Runtime runtime, std::string id)
      : runtime_(std::move(runtime)), id_(std::move(id)) {}

  Runtime runtime_;
  std::string id_;
};

}  // namespace

const char* backend_kind_name(BackendKind kind) noexcept {
  switch (kind) {
    case BackendKind::cpu:
      return "cpu";
    case BackendKind::cuda:
      return "cuda";
    case BackendKind::hip:
      return "hip";
    case BackendKind::vulkan:
      return "vulkan";
    case BackendKind::sycl:
      return "sycl";
    case BackendKind::software:
      return "software";
    case BackendKind::remote:
      return "remote";
  }
  return "unknown";
}

std::optional<BackendDescriptor> find_backend(std::string_view id) {
  if (id == "cpu-matmul" || id == "cpu") {
    return BackendDescriptor{
        .id = "cpu-matmul",
        .status = "available",
        .available = true,
        .operations = {"matmul"},
        .memory_domains = {"host_ram"},
        .detail =
            "Host CPU execution through the deterministic cpu-matmul runtime. "
            "This is software execution on a CPU, not GPU acceleration."};
  }
  if (id == "cpu-kernel") {
    std::vector<std::string> supported;
    for (const auto& operation : compute::operation_catalog()) {
      supported.push_back(operation.id);
    }
    return BackendDescriptor{
        .id = "cpu-kernel",
        .status = "available",
        .available = true,
        .operations = std::move(supported),
        .memory_domains = {"host_ram", "tensor_memory", "shared_memory",
                           "unified_memory"},
        .detail =
            "Host CPU tensor kernels for every operation in the compute "
            "catalog. Execution is software on a CPU, not GPU acceleration."};
  }
  if (id == "cuda") {
    return BackendDescriptor{
        .id = "cuda",
        .status = "unavailable",
        .available = false,
        .operations = {},
        .memory_domains = {"device_memory"},
        .detail =
            "CUDA is an interface boundary only. No CUDA driver, kernel or "
            "device-memory allocator is compiled in this build."};
  }
  if (id == "hip") {
    return BackendDescriptor{
        .id = "hip",
        .status = "unavailable",
        .available = false,
        .operations = {},
        .memory_domains = {"device_memory"},
        .detail =
            "HIP is an interface boundary only. No HIP runtime is compiled in "
            "this build."};
  }
  if (id == "vulkan") {
    return BackendDescriptor{
        .id = "vulkan",
        .status = "unavailable",
        .available = false,
        .operations = {},
        .memory_domains = {"device_memory"},
        .detail =
            "Vulkan compute is an interface boundary only. No Vulkan loader "
            "or device-memory allocator is compiled in this build."};
  }
  if (id == "sycl") {
    return BackendDescriptor{
        .id = "sycl",
        .status = "unavailable",
        .available = false,
        .operations = {},
        .memory_domains = {"device_memory"},
        .detail =
            "SYCL is an interface boundary only. No SYCL runtime is compiled "
            "in this build."};
  }
  if (id == "remote") {
    return BackendDescriptor{
        .id = "remote",
        .status = "unavailable",
        .available = false,
        .operations = {},
        .memory_domains = {"remote_memory"},
        .detail =
            "Remote execution is a contract boundary only. No transport, "
            "synchronization or failure model is implemented."};
  }
  return std::nullopt;
}

Result<std::unique_ptr<ExecutionBackend>> create_backend(std::string_view id) {
  if (id == "cpu-matmul" || id == "cpu") {
    auto backend = CpuMatmulBackend::create();
    if (!backend.ok()) {
      return backend.status();
    }
    return std::unique_ptr<ExecutionBackend>(std::move(backend.value()));
  }
  if (id == "cpu-kernel") {
    auto backend = CpuMatmulBackend::create("cpu-kernel");
    if (!backend.ok()) {
      return backend.status();
    }
    return std::unique_ptr<ExecutionBackend>(std::move(backend.value()));
  }
  const auto descriptor = find_backend(id);
  if (!descriptor.has_value()) {
    return Status(StatusCode::not_found,
                  "unknown execution backend '" + std::string(id) + "'");
  }
  return Status(StatusCode::unsupported,
                "execution backend '" + std::string(id) +
                    "' is not available: " + descriptor->detail);
}

}  // namespace avant
