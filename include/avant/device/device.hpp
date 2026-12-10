// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "avant/core/result.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/hardware/gpu.hpp"
#include "avant/scheduler/registry.hpp"

namespace avant {

struct FabricReport;

// The lifecycle state of an artificial device. A configuration is not a
// reservation, and a simulated device is never "available".
enum class DeviceState {
  defined,
  configured,
  available,
  reserved,
  busy,
  unavailable,
  failed,
  retired,
};

[[nodiscard]] const char* device_state_name(DeviceState state) noexcept;

using DeviceOperation = OperationDescriptor;

struct ResourceMapping {
  std::string resource;
  std::string domain;
  std::string provenance;
  std::string source;
  double units = 0.0;
  std::uint64_t bytes = 0;
};

struct DeviceLimits {
  double max_effective_units = 0.0;
  std::uint64_t max_memory_bytes = 0;
  std::string scope = "process-local";
};

struct DeviceTelemetry {
  bool measured = false;
  std::string detail;
};

// An artificial device is a software-defined computational resource backed by
// measured physical capacity. It is not a new CPU, GPU, RAM or VRAM device.
struct ArtificialDevice {
  std::string id;
  std::string type;
  std::string architecture;
  std::string backend;
  std::string provenance;
  DeviceState state = DeviceState::defined;
  bool executable = false;
  std::string parent_id;
  std::string profile_id;
  double logical_units = 0.0;
  std::string unit;
  double effective_units = 0.0;
  std::uint64_t declared_units = 0;
  std::uint64_t total_memory_bytes = 0;
  std::uint64_t available_memory_bytes = 0;
  std::vector<ResourceMapping> mappings;
  std::vector<std::string> memory_domains;
  std::vector<DeviceOperation> operations;
  DeviceLimits limits;
  DeviceTelemetry telemetry;
  std::string detail;
  std::vector<std::string> limitations;
};

struct MemoryDomainDescriptor {
  std::string id;
  std::string domain;
  std::string provenance;
  bool available = false;
  bool local = true;
  std::uint64_t total_bytes = 0;
  std::uint64_t available_bytes = 0;
  std::uint64_t declared_bytes = 0;
  std::string allocator;
  std::string device_id;
  std::string detail;
};

struct BackendDescriptor {
  std::string id;
  std::string status;
  bool available = false;
  std::vector<std::string> operations;
  std::vector<std::string> memory_domains;
  std::string detail;
};

struct DeviceReport {
  std::string schema;
  std::string generated_at;
  std::string os;
  std::string architecture;
  CpuInfo cpu;
  GpuReport gpus;
  std::vector<ArtificialDevice> devices;
  std::vector<MemoryDomainDescriptor> memory_domains;
  std::vector<BackendDescriptor> backends;
  std::vector<DeviceOperation> operations;
  std::vector<std::string> limitations;
};

// Builds the artificial device report from the measured fabric. The built-in
// CPU device is executable; the GPU device is present and explicitly
// unavailable. Artificial pools from avant.hardware/v1 become logical or
// simulated devices with their provenance preserved.
[[nodiscard]] Result<DeviceReport> discover_devices();

// Builds the device view for an already-created fabric, including bounded
// logical and simulated pools from avant.hardware/v1.
[[nodiscard]] Result<DeviceReport> discover_devices(
    const FabricReport& fabric);

// Hardware profiles describe desired configurations, not physical capacity.
struct ProfileRequirements {
  unsigned cpu_cores = 1;
  std::uint64_t ram_bytes = 0;
  unsigned gpu_count = 0;
  std::uint64_t vram_bytes = 0;
  std::vector<std::string> operations = {"matmul"};
  std::vector<std::string> dtypes = {"uint64"};
  bool accelerator_required = false;
};

struct HardwareProfile {
  std::string id;
  std::string category;
  std::string description;
  ProfileRequirements requirements;
  std::string detail;
};

struct HardwareProfileReport {
  std::string schema;
  std::vector<HardwareProfile> profiles;
  std::vector<std::string> limitations;
};

[[nodiscard]] const std::vector<HardwareProfile>& hardware_profiles();
[[nodiscard]] const HardwareProfile* find_hardware_profile(std::string_view id);
[[nodiscard]] std::string to_json(const HardwareProfileReport& report);

// Parses one declarative profile document:
// {"schema":"avant.profile/v1","profile":{...}}.
[[nodiscard]] Result<HardwareProfile> parse_hardware_profile(
    std::string_view text);

// Builder input. Empty optional overrides use the profile defaults. A
// configuration is rejected when the measured backends cannot support it.
struct HardwareBuildRequest {
  std::string profile_id = "general";
  std::optional<HardwareProfile> profile;
  std::optional<unsigned> cpu_cores;
  std::optional<std::uint64_t> ram_bytes;
  std::optional<unsigned> gpu_count;
  std::optional<std::uint64_t> vram_bytes;
  std::vector<std::string> operations;
  std::vector<std::string> dtypes;
};

struct HardwareBuildResult {
  std::string schema;
  std::string generated_at;
  std::string profile_id;
  std::string profile_category;
  bool feasible = false;
  std::string selected_device;
  std::string selected_backend;
  std::vector<ArtificialDevice> devices;
  std::vector<MemoryDomainDescriptor> memory_domains;
  std::vector<std::string> reasons;
  std::vector<std::string> warnings;
};

[[nodiscard]] Result<HardwareBuildResult> build_hardware(
    const HardwareBuildRequest& request);

[[nodiscard]] std::string to_json(const DeviceReport& report);
[[nodiscard]] std::string to_json(const HardwareBuildResult& result);

}  // namespace avant
