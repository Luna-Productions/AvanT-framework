// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/construction/backend.hpp"

#include <string>
#include <utility>
#include <vector>

#include "avant/version.hpp"

namespace avant {
namespace {

class CpuMatmulBackend final : public ExecutionBackend {
 public:
  static Result<std::unique_ptr<CpuMatmulBackend>> create() {
    auto runtime = Runtime::create();
    if (!runtime.ok()) {
      return runtime.status();
    }
    return std::unique_ptr<CpuMatmulBackend>(
        new CpuMatmulBackend(std::move(runtime.value())));
  }

  [[nodiscard]] std::string_view id() const noexcept override {
    return "cpu-matmul";
  }
  [[nodiscard]] std::string_view execution_class() const noexcept override {
    return "cpu";
  }
  [[nodiscard]] bool available() const noexcept override { return true; }

  [[nodiscard]] BackendDescriptor descriptor() const override {
    return {.id = "cpu-matmul",
            .status = "available",
            .available = true,
            .operations = {"matmul"},
            .memory_domains = {"host_ram"},
            .detail =
                "Host CPU execution through the deterministic cpu-matmul "
                "runtime. This is software execution on a CPU, not GPU "
                "acceleration."};
  }

  [[nodiscard]] Result<ExecutionReport> execute(
      const BackendExecutionRequest& request) const override {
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
    report.value().backend = "cpu-matmul";
    report.value().provenance = "physical";
    report.value().execution_class = "cpu";
    report.value().device_kind = "cpu";
    return report;
  }

 private:
  explicit CpuMatmulBackend(Runtime runtime) : runtime_(std::move(runtime)) {}

  Runtime runtime_;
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
