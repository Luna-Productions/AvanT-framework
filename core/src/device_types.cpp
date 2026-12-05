// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
//
// String forms of the core device enums live in core so report serialization
// does not depend on the compute library.
#include "avant/device.hpp"

namespace avant {

std::string_view to_string(BackendId backend) noexcept {
  switch (backend) {
    case BackendId::host_cpu:
      return "host_cpu";
    case BackendId::cuda:
      return "cuda";
    case BackendId::hip:
      return "hip";
    case BackendId::vulkan:
      return "vulkan";
  }
  return "unknown";
}

std::string_view to_string(DeviceKind kind) noexcept {
  switch (kind) {
    case DeviceKind::cpu:
      return "cpu";
    case DeviceKind::gpu:
      return "gpu";
    case DeviceKind::accelerator:
      return "accelerator";
  }
  return "unknown";
}

std::string_view to_string(Isolation isolation) noexcept {
  switch (isolation) {
    case Isolation::none:
      return "none";
    case Isolation::shared_time_sliced:
      return "shared_time_sliced";
    case Isolation::shared_sm_percentage:
      return "shared_sm_percentage";
    case Isolation::physical_partition:
      return "physical_partition";
    case Isolation::exclusive:
      return "exclusive";
  }
  return "none";
}

bool isolation_covers(Isolation available, Isolation required) noexcept {
  return static_cast<std::uint8_t>(available) >= static_cast<std::uint8_t>(required);
}

}  // namespace avant
