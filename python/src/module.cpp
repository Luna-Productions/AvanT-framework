// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <pybind11/pybind11.h>

#include "bindings.hpp"
#include "errors.hpp"

PYBIND11_MODULE(_avant, module) {
  module.doc() =
      "Native Python bindings for the AvanT artificial-hardware framework.";
  avant::python::register_exceptions(module);
  avant::python::bind_version(module);
  avant::python::bind_discovery(module);
  avant::python::bind_architecture(module);
  avant::python::bind_compute(module);
  avant::python::bind_runtime(module);
  avant::python::bind_evolution(module);
}
