// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <pybind11/pybind11.h>

namespace avant::python {

void bind_version(pybind11::module_& module);
void bind_discovery(pybind11::module_& module);
void bind_architecture(pybind11::module_& module);
void bind_ahr(pybind11::module_& module);
void bind_compute(pybind11::module_& module);
void bind_runtime(pybind11::module_& module);
void bind_evolution(pybind11::module_& module);

}  // namespace avant::python
