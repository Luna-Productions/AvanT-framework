// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "avant/error.hpp"

namespace avant {

enum class BackendId : std::uint8_t {
  host_cpu,
  cuda,
  hip,
  vulkan,
};

std::string_view to_string(BackendId backend) noexcept;

enum class DeviceKind : std::uint8_t {
  cpu,
  gpu,
  accelerator,
};

std::string_view to_string(DeviceKind kind) noexcept;

// Strength of the guarantee that one workload cannot disturb another.
// Ordered weakest to strongest; the numeric order is part of the contract.
enum class Isolation : std::uint8_t {
  none = 0,                  // no guarantee beyond memory safety of the API
  shared_time_sliced = 1,    // concurrent kernels, no latency guarantee
  shared_sm_percentage = 2,  // e.g. MPS active-thread percentage
  physical_partition = 3,    // e.g. MIG GPU instance
  exclusive = 4,             // whole device reserved for one workload
};

std::string_view to_string(Isolation isolation) noexcept;

// True when `available` is at least as strong as `required`.
bool isolation_covers(Isolation available, Isolation required) noexcept;

struct ComputeCapability {
  std::uint32_t major{0};
  std::uint32_t minor{0};
};

struct PhysicalDevice {
  BackendId backend{BackendId::host_cpu};
  std::uint32_t index{0};
  DeviceKind kind{DeviceKind::cpu};
  std::string name;
  std::uint64_t memory_bytes{0};
  std::string driver_version;
  std::optional<ComputeCapability> compute_capability;
  // Strongest isolation the platform exposes for this device. Reported as
  // discovered; never upgraded by AvanT.
  Isolation max_isolation{Isolation::none};
};

struct DeviceQuota {
  std::uint64_t memory_bytes{0};
  double compute_fraction{0.0};
};

// A logical device is a view over a physical device: a quota plus an isolation
// guarantee. It never represents capacity the hardware does not have, so the
// catalog rejects any quota that does not fit its physical backing.
struct LogicalDevice {
  std::string name;
  BackendId backend{BackendId::host_cpu};
  std::uint32_t physical_index{0};
  DeviceQuota quota;
  Isolation isolation{Isolation::none};
};

// Validates and tracks logical devices against their physical backing.
//
// Rules enforced by add_logical():
//  - the referenced physical device must exist;
//  - name must be non-empty and unique;
//  - quota.memory_bytes must be > 0 and fit in the uncommitted device memory
//    (memory is never oversubscribed);
//  - quota.compute_fraction must be in (0, 1] and, unless the logical device is
//    shared_time_sliced, the fractions committed to a device must sum to <= 1;
//  - the requested isolation must be covered by the device's max_isolation.
class DeviceCatalog {
public:
  void add_physical(PhysicalDevice device);

  Status add_logical(LogicalDevice device);

  std::span<const PhysicalDevice> physical_devices() const noexcept { return physical_; }
  std::span<const LogicalDevice> logical_devices() const noexcept { return logical_; }

  const PhysicalDevice* find_physical(BackendId backend, std::uint32_t index) const noexcept;

  std::uint64_t committed_memory_bytes(BackendId backend, std::uint32_t index) const noexcept;
  double committed_compute_fraction(BackendId backend, std::uint32_t index) const noexcept;

private:
  std::vector<PhysicalDevice> physical_;
  std::vector<LogicalDevice> logical_;
};

}  // namespace avant
