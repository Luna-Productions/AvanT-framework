// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include "avant/core/stop.hpp"
#include <string>
#include <string_view>
#include <vector>

#include "avant/compute/tensor.hpp"
#include "avant/core/result.hpp"

namespace avant::compute {

struct ComponentInfo {
  std::string id;
  std::string execution;
  std::vector<std::string> operations;
  std::vector<std::string> dtypes;
  std::string detail;
};

struct OperationInfo {
  std::string id;
  std::string category;
  std::string backend;
  std::vector<std::string> dtypes;
  std::vector<std::string> input_types;
  std::vector<std::string> output_types;
  std::string semantics;
  std::vector<std::string> parameters;
  unsigned min_inputs = 1;
  unsigned max_inputs = 1;
};

// Returns the operations implemented by the CPU tensor runtime.
[[nodiscard]] const std::vector<OperationInfo>& operation_catalog();

// Returns the logical processing-unit kinds and their execution semantics.
[[nodiscard]] const std::vector<ComponentInfo>& component_catalog();

[[nodiscard]] std::string operation_catalog_json();
[[nodiscard]] std::string component_catalog_json();

[[nodiscard]] const OperationInfo* find_operation_info(std::string_view id);
[[nodiscard]] bool operation_supports_dtype(std::string_view id,
                                            std::string_view dtype);
[[nodiscard]] bool unit_kind_supports_operation(std::string_view unit_kind,
                                                std::string_view operation);

struct OperationParams {
  std::int64_t axis = -1;
  double epsilon = 1e-5;
  double scale = 0.0;
  bool causal = false;
  std::vector<std::uint64_t> shape;
};

struct OperationResult {
  Tensor output;
  std::string detail;
};

// Dispatches a real CPU kernel. The allocator is mandatory for every output;
// there is no hidden global allocation path.
[[nodiscard]] Result<OperationResult> execute_operation(
    std::string_view operation, const std::vector<Tensor>& inputs,
    const OperationParams& params, unsigned threads, avant::StopToken token,
    const BufferAllocator& allocator);

}  // namespace avant::compute
