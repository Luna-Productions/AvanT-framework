// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace avant {

struct OperationDescriptor {
  std::string id;
  std::string category;
  std::string status;
  std::string backend;
  std::vector<std::string> dtypes;
  std::string detail;
};

struct WorkloadDescriptor {
  std::string id;
  std::string backend;
  std::string memory_domain;
  std::vector<std::string> operations;
  std::vector<std::string> framework_adapters;
  std::string detail;
};

struct FrameworkAdapterDescriptor {
  std::string id;
  std::string status;
  std::string detail;
};

[[nodiscard]] const std::vector<OperationDescriptor>& operations();
[[nodiscard]] const OperationDescriptor* find_operation(std::string_view id);
[[nodiscard]] bool operation_is_executable(std::string_view id);
[[nodiscard]] const std::vector<WorkloadDescriptor>& workloads();
[[nodiscard]] const std::vector<FrameworkAdapterDescriptor>& framework_adapters();
[[nodiscard]] const WorkloadDescriptor* find_workload(std::string_view id);
[[nodiscard]] const FrameworkAdapterDescriptor* find_framework_adapter(
    std::string_view id);
[[nodiscard]] bool workload_supports_framework(std::string_view workload,
                                               std::string_view framework);

inline constexpr std::string_view kCpuMatmulWorkload = "cpu-matmul";
inline constexpr std::string_view kCpuTensorWorkload = "cpu-tensor";
inline constexpr std::string_view kNativeLibraryFramework = "native-library";

}  // namespace avant
