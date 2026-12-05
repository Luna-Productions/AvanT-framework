// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/scheduler/registry.hpp"

#include <algorithm>

namespace avant {

const std::vector<OperationDescriptor>& operations() {
  static const std::vector<OperationDescriptor> registry = {
      {
          .id = "matmul",
          .category = "tensor",
          .status = "implemented",
          .backend = "cpu-matmul",
          .dtypes = {"uint64"},
          .detail =
              "Deterministic CPU matrix multiplication over uint64 values. "
              "This is the only operation with a real execution path in this "
              "build.",
      },
      {
          .id = "elementwise",
          .category = "tensor",
          .status = "proposed",
          .backend = "",
          .dtypes = {},
          .detail = "No element-wise kernel or backend is implemented.",
      },
      {
          .id = "reduction",
          .category = "tensor",
          .status = "proposed",
          .backend = "",
          .dtypes = {},
          .detail = "No reduction kernel or backend is implemented.",
      },
      {
          .id = "attention",
          .category = "transformer",
          .status = "proposed",
          .backend = "",
          .dtypes = {},
          .detail = "No attention kernel or backend is implemented.",
      },
  };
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
