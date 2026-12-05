// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/device.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace avant {
namespace {

constexpr double kFractionEpsilon = 1e-9;

std::string device_key(BackendId backend, std::uint32_t index) {
  std::string key(to_string(backend));
  key.push_back(':');
  key.append(std::to_string(index));
  return key;
}

}  // namespace

void DeviceCatalog::add_physical(PhysicalDevice device) {
  physical_.push_back(std::move(device));
}

const PhysicalDevice* DeviceCatalog::find_physical(BackendId backend,
                                                   std::uint32_t index) const noexcept {
  for (const auto& device : physical_) {
    if (device.backend == backend && device.index == index) {
      return &device;
    }
  }
  return nullptr;
}

std::uint64_t DeviceCatalog::committed_memory_bytes(BackendId backend,
                                                    std::uint32_t index) const noexcept {
  std::uint64_t total = 0;
  for (const auto& device : logical_) {
    if (device.backend == backend && device.physical_index == index) {
      total += device.quota.memory_bytes;
    }
  }
  return total;
}

double DeviceCatalog::committed_compute_fraction(BackendId backend,
                                                 std::uint32_t index) const noexcept {
  double total = 0.0;
  for (const auto& device : logical_) {
    if (device.backend == backend && device.physical_index == index) {
      total += device.quota.compute_fraction;
    }
  }
  return total;
}

Status DeviceCatalog::add_logical(LogicalDevice device) {
  if (device.name.empty()) {
    return fail(ErrorCode::invalid_argument, "logical device name must not be empty");
  }

  const bool duplicate =
      std::any_of(logical_.begin(), logical_.end(),
                  [&](const LogicalDevice& existing) { return existing.name == device.name; });
  if (duplicate) {
    return fail(ErrorCode::invalid_argument, "logical device name already exists", device.name);
  }

  const PhysicalDevice* physical = find_physical(device.backend, device.physical_index);
  if (physical == nullptr) {
    return fail(ErrorCode::not_found, "physical device not found",
                device_key(device.backend, device.physical_index));
  }

  if (device.quota.memory_bytes == 0) {
    return fail(ErrorCode::invalid_argument, "quota.memory_bytes must be greater than zero",
                device.name);
  }
  if (!(device.quota.compute_fraction > 0.0) || device.quota.compute_fraction > 1.0) {
    return fail(ErrorCode::invalid_argument, "quota.compute_fraction must be in the range (0, 1]",
                device.name);
  }

  if (!isolation_covers(physical->max_isolation, device.isolation)) {
    std::string message = "requested isolation ";
    message.append(to_string(device.isolation))
        .append(" is not offered by the device (max ")
        .append(to_string(physical->max_isolation))
        .append(")");
    return fail(ErrorCode::not_supported, std::move(message), device.name);
  }

  const std::uint64_t committed = committed_memory_bytes(device.backend, device.physical_index);
  const std::uint64_t available =
      physical->memory_bytes > committed ? physical->memory_bytes - committed : 0;
  if (device.quota.memory_bytes > available) {
    std::string context = device_key(device.backend, device.physical_index);
    context.append(": requested ").append(std::to_string(device.quota.memory_bytes));
    context.append(", remaining ").append(std::to_string(available));
    return fail(ErrorCode::resource_exhausted,
                "quota exceeds remaining device memory; AvanT never oversubscribes memory",
                std::move(context));
  }

  if (device.isolation != Isolation::shared_time_sliced) {
    const double committed_fraction =
        committed_compute_fraction(device.backend, device.physical_index);
    if (committed_fraction + device.quota.compute_fraction > 1.0 + kFractionEpsilon) {
      std::string context = device_key(device.backend, device.physical_index);
      context.append(": committed fraction ").append(std::to_string(committed_fraction));
      return fail(ErrorCode::resource_exhausted,
                  "compute fraction oversubscribed; only shared_time_sliced devices may "
                  "overlap in time",
                  std::move(context));
    }
  }

  logical_.push_back(std::move(device));
  return {};
}

}  // namespace avant
