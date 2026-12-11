// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "avant/core/result.hpp"

namespace avant {

inline constexpr std::string_view kGpuReportSchema =
    "avant.hardware-gpu/v1";

// A physical display/3D controller discovered on the host. Discovery does not
// imply that AvanT can execute work on it: no GPU execution backend is
// implemented in this milestone.
struct PhysicalGpu {
  std::string id;
  std::string pci_address;
  std::string vendor_id;
  std::string device_id;
  std::string class_code;
  std::string driver;
  std::string render_node;
  std::uint64_t vram_bytes = 0;
  bool vram_known = false;
  std::string provenance = "physical";
  std::string detail;
};

struct GpuReport {
  std::string schema;
  std::string generated_at;
  std::string os;
  std::string source;
  std::vector<PhysicalGpu> physical_gpus;
  std::vector<std::string> limitations;
};

// Discovers physical display controllers through the platform's device tree.
// Linux uses /sys/class/drm and /sys/bus/pci. Other platforms return an empty
// report with an explicit unsupported source rather than inventing a device.
[[nodiscard]] Result<GpuReport> discover_gpus();

// Testable sysfs-root variant. Production callers use discover_gpus().
[[nodiscard]] Result<GpuReport> discover_gpus_at(std::string_view sysfs_root);

[[nodiscard]] std::string to_json(const GpuReport& report);

}  // namespace avant
