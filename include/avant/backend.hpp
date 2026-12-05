// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "avant/capability.hpp"
#include "avant/device.hpp"

namespace avant {

// Result of inspecting one backend. `discovery` describes how complete the
// observation is; `execution` describes whether AvanT can run work on it.
// Both are reported separately so a detected device is never mistaken for a
// usable execution path.
struct BackendProbeResult {
  BackendId backend{BackendId::host_cpu};
  Availability availability{Availability::unknown};
  Maturity discovery{Maturity::proposed};
  Maturity execution{Maturity::proposed};
  std::string detail;
  std::string runtime_library;
  std::vector<PhysicalDevice> devices;
};

class BackendProbe {
public:
  virtual ~BackendProbe() = default;

  virtual BackendId backend() const noexcept = 0;

  // Observation only: probes must not allocate device memory, initialize
  // contexts beyond what discovery requires, or claim execution support.
  virtual BackendProbeResult probe() const = 0;
};

// Probes shipped with the foundation milestone: host CPU, CUDA driver API,
// HIP runtime and Vulkan loader presence.
std::vector<std::unique_ptr<BackendProbe>> make_default_probes();

}  // namespace avant
