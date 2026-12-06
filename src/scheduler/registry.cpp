// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/scheduler/registry.hpp"

#include <algorithm>

#include "avant/compute/operations.hpp"

namespace avant {

const std::vector<OperationDescriptor>& operations() {
  static const std::vector<OperationDescriptor> registry = [] {
    std::vector<OperationDescriptor> result;
    for (const auto& operation : compute::operation_catalog()) {
      result.push_back({
          .id = operation.id,
          .category = operation.category,
          .status = "implemented",
          .backend = operation.backend,
          .dtypes = operation.dtypes,
          .detail = operation.semantics,
      });
    }
    return result;
  }();
  return registry;
}

const OperationDescriptor* find_operation(std::string_view id) {
  const auto& registry = operations();
  const auto match = std::find_if(
      registry.begin(), registry.end(),
      [id](const OperationDescriptor& item) { return item.id == id; });
  return match == registry.end() ? nullptr : &*match;
}

bool operation_is_executable(std::string_view id) {
  const OperationDescriptor* operation = find_operation(id);
  return operation != nullptr && operation->status == "implemented" &&
         !operation->backend.empty();
}

const std::vector<WorkloadDescriptor>& workloads() {
  static const std::vector<WorkloadDescriptor> registry = {
      {
          .id = std::string(kCpuMatmulWorkload),
          .backend = "cpu-matmul",
          .memory_domain = "host_ram",
          .operations = {"matmul"},
          .framework_adapters = {std::string(kNativeCliFramework)},
          .detail =
              "Deterministic CPU matrix multiplication with a measured "
              "checksum.",
      },
      {
          .id = std::string(kCpuTensorWorkload),
          .backend = "cpu-kernel",
          .memory_domain = "host_ram",
          .operations = {"matmul", "add", "subtract", "multiply",
                         "divide", "relu", "sigmoid", "tanh", "gelu",
                         "scale", "vector_add", "vector_scale",
                         "reduce_sum", "reduce_mean", "reduce_max",
                         "transpose", "reshape", "softmax", "layer_norm",
                         "attention"},
          .framework_adapters = {std::string(kNativeCliFramework)},
          .detail =
              "Tensor operation graph over real CPU kernels with allocated "
              "tensor storage and measured execution.",
      },
  };
  return registry;
}

const std::vector<FrameworkAdapterDescriptor>& framework_adapters() {
  static const std::vector<FrameworkAdapterDescriptor> registry = {
      {
          .id = std::string(kNativeCliFramework),
          .status = "implemented",
          .detail =
              "Versioned AvanT CLI JSON contracts over a process boundary.",
      },
      {
          .id = "pytorch",
          .status = "proposed",
          .detail =
              "No torch.cuda shim or PyTorch backend is implemented. No "
              "compatibility is claimed.",
      },
  };
  return registry;
}

const WorkloadDescriptor* find_workload(std::string_view id) {
  const auto& registry = workloads();
  const auto match = std::find_if(registry.begin(), registry.end(),
                                  [id](const WorkloadDescriptor& item) {
                                    return item.id == id;
                                  });
  return match == registry.end() ? nullptr : &*match;
}

const FrameworkAdapterDescriptor* find_framework_adapter(std::string_view id) {
  const auto& registry = framework_adapters();
  const auto match = std::find_if(
      registry.begin(), registry.end(),
      [id](const FrameworkAdapterDescriptor& item) { return item.id == id; });
  return match == registry.end() ? nullptr : &*match;
}

bool workload_supports_framework(std::string_view workload,
                                 std::string_view framework) {
  const WorkloadDescriptor* descriptor = find_workload(workload);
  if (descriptor == nullptr) {
    return false;
  }
  return std::find(descriptor->framework_adapters.begin(),
                   descriptor->framework_adapters.end(),
                   framework) != descriptor->framework_adapters.end();
}

}  // namespace avant
