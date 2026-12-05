// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
//
// Vulkan loader detection. Creating an instance and enumerating physical
// devices is deliberately deferred: the M1 probe reports what it can verify
// without initializing a graphics/compute instance in the caller's process.
#include "avant/backends/dynamic_library.hpp"
#include "avant/backends/probes.hpp"

#include <cstdint>
#include <string>

namespace avant {
namespace {

using VkEnumerateInstanceVersion = int (*)(std::uint32_t*);

class VulkanProbe final : public BackendProbe {
public:
  BackendId backend() const noexcept override { return BackendId::vulkan; }

  BackendProbeResult probe() const override {
    BackendProbeResult result;
    result.backend = BackendId::vulkan;
    result.execution = Maturity::proposed;

    const char* candidates[] = {"libvulkan.so.1", "libvulkan.so"};
    std::string last_error = "not attempted";

    for (const char* candidate : candidates) {
      auto library = DynamicLibrary::open(candidate);
      if (!library) {
        last_error = format(library.error());
        continue;
      }

      result.runtime_library = candidate;
      result.availability = Availability::available;
      result.discovery = Maturity::partial;

      auto version_fn =
          load_symbol<VkEnumerateInstanceVersion>(*library, "vkEnumerateInstanceVersion");
      if (!version_fn) {
        result.detail =
            "Vulkan 1.0 loader (vkEnumerateInstanceVersion absent); physical "
            "device enumeration is not implemented in M1";
        return result;
      }

      std::uint32_t version = 0;
      if ((*version_fn)(&version) != 0) {
        result.availability = Availability::degraded;
        result.detail =
            "loader present but vkEnumerateInstanceVersion failed; enumeration "
            "not implemented in M1";
        return result;
      }

      const std::uint32_t major = version >> 22U;
      const std::uint32_t minor = (version >> 12U) & 0x3FFU;
      const std::uint32_t patch = version & 0xFFFU;
      result.detail = "loader API " + std::to_string(major) + "." + std::to_string(minor) + "." +
                      std::to_string(patch) +
                      "; physical device enumeration is not implemented in M1";
      return result;
    }

    result.availability = Availability::unavailable;
    result.discovery = Maturity::partial;
    result.detail = "no Vulkan loader found: " + last_error;
    return result;
  }
};

}  // namespace

std::unique_ptr<BackendProbe> make_vulkan_probe() {
  return std::make_unique<VulkanProbe>();
}

}  // namespace avant
