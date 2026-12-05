// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
//
// HIP discovery through the runtime API loaded with dlopen(). The probe reads
// only device count, name, memory and runtime version: structures whose layout
// changes between ROCm releases are deliberately not touched.
#include "avant/backends/dynamic_library.hpp"
#include "avant/backends/probes.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace avant {
namespace {

using HipGetDeviceCount = int (*)(int*);
using HipDeviceGetName = int (*)(char*, int, int);
using HipDeviceTotalMem = int (*)(std::size_t*, int);
using HipRuntimeGetVersion = int (*)(int*);

std::string hip_version_string(int version) {
  if (version <= 0) {
    return "unknown";
  }
  const int major = version / 10000000;
  const int minor = (version / 100000) % 100;
  const int patch = version % 100000;
  return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

class HipProbe final : public BackendProbe {
public:
  BackendId backend() const noexcept override { return BackendId::hip; }

  BackendProbeResult probe() const override {
    BackendProbeResult result;
    result.backend = BackendId::hip;
    result.execution = Maturity::proposed;

    const char* candidates[] = {"libamdhip64.so", "libamdhip64.so.7", "libamdhip64.so.6"};
    std::string last_error = "not attempted";

    for (const char* candidate : candidates) {
      auto library = DynamicLibrary::open(candidate);
      if (!library) {
        last_error = format(library.error());
        continue;
      }

      result.runtime_library = candidate;

      auto count_fn = load_symbol<HipGetDeviceCount>(*library, "hipGetDeviceCount");
      auto name_fn = load_symbol<HipDeviceGetName>(*library, "hipDeviceGetName");
      auto mem_fn = load_symbol<HipDeviceTotalMem>(*library, "hipDeviceTotalMem");
      auto version_fn = load_symbol<HipRuntimeGetVersion>(*library, "hipRuntimeGetVersion");

      if (!count_fn || !name_fn || !mem_fn || !version_fn) {
        result.availability = Availability::degraded;
        result.discovery = Maturity::partial;
        result.detail = "HIP runtime present but required entry points are missing";
        return result;
      }

      int runtime_version = 0;
      const std::string runtime_text = (*version_fn)(&runtime_version) == 0
                                           ? hip_version_string(runtime_version)
                                           : std::string("unknown");

      int device_count = 0;
      if (const int status = (*count_fn)(&device_count); status != 0) {
        result.availability = Availability::unavailable;
        result.discovery = Maturity::partial;
        result.detail = "hipGetDeviceCount failed with code " + std::to_string(status);
        return result;
      }

      if (device_count == 0) {
        result.availability = Availability::unavailable;
        result.discovery = Maturity::partial;
        result.detail = "HIP runtime loaded, no devices reported; runtime " + runtime_text;
        return result;
      }

      for (int index = 0; index < device_count; ++index) {
        PhysicalDevice device;
        device.backend = BackendId::hip;
        device.index = static_cast<std::uint32_t>(index);
        device.kind = DeviceKind::gpu;
        device.driver_version = runtime_text;
        device.max_isolation = Isolation::shared_time_sliced;

        char name[256] = {};
        if ((*name_fn)(name, static_cast<int>(sizeof(name)), index) == 0) {
          device.name = name;
        } else {
          device.name = "hip:" + std::to_string(index);
        }

        std::size_t total_memory = 0;
        if ((*mem_fn)(&total_memory, index) == 0) {
          device.memory_bytes = static_cast<std::uint64_t>(total_memory);
        }

        result.devices.push_back(std::move(device));
      }

      result.availability = Availability::available;
      result.discovery = Maturity::partial;
      result.detail = std::to_string(device_count) + " device(s); HIP runtime " + runtime_text +
                      "; compute capability and partitioning not queried in M1";
      return result;
    }

    result.availability = Availability::unavailable;
    result.discovery = Maturity::partial;
    result.detail = "no HIP runtime library found: " + last_error;
    return result;
  }
};

}  // namespace

std::unique_ptr<BackendProbe> make_hip_probe() {
  return std::make_unique<HipProbe>();
}

}  // namespace avant
