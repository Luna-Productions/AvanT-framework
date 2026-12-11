// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/hardware/gpu.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

namespace fs = std::filesystem;

std::string os_name() {
#if defined(__ANDROID__)
  return "android";
#elif defined(__linux__)
  return "linux";
#elif defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "unknown";
#endif
}

std::string trim(std::string value) {
  const auto first = std::find_if_not(value.begin(), value.end(), [](char ch) {
    return std::isspace(static_cast<unsigned char>(ch)) != 0;
  });
  const auto last = std::find_if_not(value.rbegin(), value.rend(), [](char ch) {
    return std::isspace(static_cast<unsigned char>(ch)) != 0;
  }).base();
  if (first >= last) {
    return {};
  }
  return std::string(first, last);
}

std::optional<std::string> read_text(const fs::path& path) {
  std::ifstream file(path);
  if (!file) {
    return std::nullopt;
  }
  std::ostringstream content;
  content << file.rdbuf();
  return trim(content.str());
}

std::optional<std::uint64_t> read_u64(const fs::path& path) {
  const auto text = read_text(path);
  if (!text || text->empty()) {
    return std::nullopt;
  }
  std::istringstream stream(*text);
  std::uint64_t value = 0;
  if (!(stream >> value)) {
    return std::nullopt;
  }
  return value;
}

std::string symlink_name(const fs::path& path) {
  std::error_code error;
  const auto target = fs::read_symlink(path, error);
  if (error) {
    return {};
  }
  return target.filename().string();
}

bool is_display_class(std::string_view class_code) {
  return class_code.size() >= 4 && class_code.substr(0, 4) == "0x03";
}

std::string render_node(const fs::path& device) {
  std::error_code error;
  const fs::path drm = device / "drm";
  if (!fs::is_directory(drm, error)) {
    return {};
  }
  for (const auto& entry : fs::directory_iterator(drm, error)) {
    if (error) {
      break;
    }
    const std::string name = entry.path().filename().string();
    if (name.rfind("renderD", 0) == 0) {
      return name;
    }
  }
  return {};
}

void read_driver_and_vram(PhysicalGpu& gpu, const fs::path& device) {
  gpu.driver = symlink_name(device / "driver");
  if (const auto vram = read_u64(device / "mem_info_vram_total")) {
    gpu.vram_bytes = *vram;
    gpu.vram_known = true;
  } else if (const auto vram = read_u64(device / "lmem_total_bytes")) {
    gpu.vram_bytes = *vram;
    gpu.vram_known = true;
  }
  gpu.render_node = render_node(device);
}

void fill_pci_identity(PhysicalGpu& gpu, const fs::path& device,
                       std::string_view fallback_address) {
  gpu.pci_address = std::string(fallback_address);
  if (gpu.pci_address.empty()) {
    gpu.pci_address = device.filename().string();
  }
  gpu.id = "gpu:pci:" + gpu.pci_address;
  gpu.vendor_id = read_text(device / "vendor").value_or("");
  gpu.device_id = read_text(device / "device").value_or("");
  gpu.class_code = read_text(device / "class").value_or("");
  read_driver_and_vram(gpu, device);
  gpu.provenance = "physical";
  gpu.detail =
      "Physical display controller discovered through the host device tree. "
      "Discovery reports hardware capacity only; no GPU execution backend is "
      "implemented for this device.";
  if (!gpu.vram_known) {
    gpu.detail += " VRAM was not exposed by the kernel driver.";
  }
}

bool already_present(const std::vector<PhysicalGpu>& gpus,
                     const std::string& pci_address) {
  return std::any_of(gpus.begin(), gpus.end(), [&](const PhysicalGpu& gpu) {
    return gpu.pci_address == pci_address;
  });
}

void scan_drm(const fs::path& root, GpuReport& report, bool& found) {
  std::error_code error;
  const fs::path drm = root / "class" / "drm";
  if (!fs::is_directory(drm, error)) {
    return;
  }
  for (const auto& entry : fs::directory_iterator(drm, error)) {
    if (error) {
      break;
    }
    const std::string name = entry.path().filename().string();
    if (name.rfind("card", 0) != 0 ||
        !std::all_of(name.begin() + 4, name.end(), [](char ch) {
          return std::isdigit(static_cast<unsigned char>(ch)) != 0;
        })) {
      continue;
    }
    const fs::path device = entry.path() / "device";
    if (!fs::exists(device, error)) {
      continue;
    }
    std::string address = symlink_name(entry.path() / "device");
    if (address.empty()) {
      address = device.filename().string();
    }
    if (already_present(report.physical_gpus, address)) {
      continue;
    }
    PhysicalGpu gpu;
    fill_pci_identity(gpu, device, address);
    if (!is_display_class(gpu.class_code)) {
      continue;
    }
    report.physical_gpus.push_back(std::move(gpu));
    found = true;
  }
  if (found) {
    report.source = "linux-sysfs-drm";
  }
}

void scan_pci(const fs::path& root, GpuReport& report, bool& found) {
  std::error_code error;
  const fs::path devices = root / "bus" / "pci" / "devices";
  if (!fs::is_directory(devices, error)) {
    return;
  }
  for (const auto& entry : fs::directory_iterator(devices, error)) {
    if (error) {
      break;
    }
    const std::string address = entry.path().filename().string();
    if (already_present(report.physical_gpus, address)) {
      continue;
    }
    const std::string class_code =
        read_text(entry.path() / "class").value_or("");
    if (!is_display_class(class_code)) {
      continue;
    }
    PhysicalGpu gpu;
    fill_pci_identity(gpu, entry.path(), address);
    report.physical_gpus.push_back(std::move(gpu));
    found = true;
  }
  if (found && report.source.empty()) {
    report.source = "linux-sysfs-pci";
  }
}

}  // namespace

Result<GpuReport> discover_gpus_at(std::string_view sysfs_root) {
  GpuReport report;
  report.schema = std::string(kGpuReportSchema);
  report.generated_at = utc_now_iso8601();
  report.os = os_name();
#if defined(__linux__)
  const fs::path root(sysfs_root);
  std::error_code error;
  if (!fs::is_directory(root, error)) {
    return Status(StatusCode::not_found,
                  "sysfs root does not exist: " + root.string());
  }
  bool found = false;
  scan_drm(root, report, found);
  scan_pci(root, report, found);
  if (report.source.empty()) {
    report.source = found ? "linux-sysfs" : "linux-sysfs-none";
  }
  if (!found) {
    report.limitations.push_back(
        "No physical display controller was discovered in the supplied sysfs "
        "tree.");
  }
#else
  (void)sysfs_root;
  report.source = "unsupported";
  report.limitations.push_back(
      "Physical GPU discovery is implemented only on Linux sysfs in this "
      "milestone; no device is reported on this platform.");
#endif
  report.limitations.push_back(
      "VRAM is reported only when the kernel driver exposes it; an unknown "
      "VRAM size is never replaced with host RAM.");
  report.limitations.push_back(
      "Physical GPU discovery does not imply GPU execution. AvanT has no "
      "CUDA, HIP, Vulkan, SYCL or passthrough backend in this milestone.");
  return report;
}

Result<GpuReport> discover_gpus() {
#if defined(__linux__)
  return discover_gpus_at("/sys");
#else
  return discover_gpus_at("");
#endif
}

std::string to_json(const GpuReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(report.generated_at) << ",\n";
  out << "  \"os\": " << json::quote(report.os) << ",\n";
  out << "  \"source\": " << json::quote(report.source) << ",\n";
  out << "  \"count\": " << report.physical_gpus.size() << ",\n";
  out << "  \"physical_gpus\": [\n";
  for (std::size_t index = 0; index < report.physical_gpus.size(); ++index) {
    const auto& gpu = report.physical_gpus[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(gpu.id) << ",\n";
    out << "      \"pci_address\": " << json::quote(gpu.pci_address) << ",\n";
    out << "      \"vendor_id\": " << json::quote(gpu.vendor_id) << ",\n";
    out << "      \"device_id\": " << json::quote(gpu.device_id) << ",\n";
    out << "      \"class_code\": " << json::quote(gpu.class_code) << ",\n";
    out << "      \"driver\": " << json::quote(gpu.driver) << ",\n";
    out << "      \"render_node\": " << json::quote(gpu.render_node) << ",\n";
    out << "      \"vram_bytes\": " << gpu.vram_bytes << ",\n";
    out << "      \"vram_known\": " << (gpu.vram_known ? "true" : "false")
        << ",\n";
    out << "      \"provenance\": " << json::quote(gpu.provenance) << ",\n";
    out << "      \"executable\": false,\n";
    out << "      \"backend\": null,\n";
    out << "      \"detail\": " << json::quote(gpu.detail) << "\n";
    out << "    }" << (index + 1 == report.physical_gpus.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"limitations\": " << json::array(report.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
