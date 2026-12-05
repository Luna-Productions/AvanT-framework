// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <memory>

#include "avant/backend.hpp"

namespace avant {

std::unique_ptr<BackendProbe> make_host_cpu_probe();
std::unique_ptr<BackendProbe> make_cuda_probe();
std::unique_ptr<BackendProbe> make_hip_probe();
std::unique_ptr<BackendProbe> make_vulkan_probe();

}  // namespace avant
