// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "avant/compute/operations.hpp"
#include "avant/compute/tensor.hpp"
#include "avant/construction/construction.hpp"
#include "avant/core/result.hpp"
#include "avant/core/status.hpp"
#include "avant/device/device.hpp"
#include "avant/evolution/evolution.hpp"
#include "avant/fabric/fabric.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/runtime/execution.hpp"
#include "avant/version.hpp"

#include "errors.hpp"

namespace avant::python {

namespace py = pybind11;

inline compute::DType dtype_from_string(const std::string& name) {
  return take(compute::parse_dtype(name));
}

inline ProcessingUnitKind unit_kind_from_string(const std::string& name) {
  if (name == "general") {
    return ProcessingUnitKind::general;
  }
  if (name == "matrix") {
    return ProcessingUnitKind::matrix;
  }
  if (name == "tensor") {
    return ProcessingUnitKind::tensor;
  }
  if (name == "vector") {
    return ProcessingUnitKind::vector;
  }
  if (name == "parallel") {
    return ProcessingUnitKind::parallel;
  }
  if (name == "reduction") {
    return ProcessingUnitKind::reduction;
  }
  if (name == "transform") {
    return ProcessingUnitKind::transform;
  }
  if (name == "specialized") {
    return ProcessingUnitKind::specialized;
  }
  throw InvalidArgumentError("unknown processing unit kind '" + name + "'");
}

inline std::string read_text_file(const std::string& path) {
  std::ifstream input(path);
  if (!input) {
    throw NotFoundError("cannot open file '" + path + "'");
  }
  std::ostringstream contents;
  contents << input.rdbuf();
  if (!input.good() && !input.eof()) {
    throw InternalError("cannot read file '" + path + "'");
  }
  return contents.str();
}

inline std::string execution_state_string(ExecutionState state) {
  return execution_state_name(state);
}

}  // namespace avant::python
