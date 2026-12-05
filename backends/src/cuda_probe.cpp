// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
//
// CUDA discovery through the driver API loaded with dlopen(). AvanT does not
// link against libcuda, so a host without an NVIDIA driver is a normal,
// reportable condition and CI needs no CUDA toolkit.
#include "avant/backends/dynamic_library.hpp"
#include "avant/backends/probes.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace avant {
namespace {

constexpr int kCudaSuccess = 0;
constexpr int kCudaErrorNoDevice = 100;
constexpr int kCudaErrorInsufficientDriver = 35;

// CUdevice_attribute values from cuda.h (stable ABI, part of the driver API).
constexpr int kAttrComputeCapabilityMajor = 75;
constexpr int kAttrComputeCapabilityMinor = 76;

using CuInit = int (*)();
using CuDriverGetVersion = int (*)(int*);
using CuDeviceGetCount = int (*)(int*);
using CuDeviceGetName = int (*)(char*, int, int);
using CuDeviceTotalMem = int (*)(std::size_t*, int);
using CuDeviceGetAttribute = int (*)(int*, int, int);

struct CudaApi {
  CuInit init{nullptr};
  CuDriverGetVersion driver_get_version{nullptr};
  CuDeviceGetCount device_get_count{nullptr};
  CuDeviceGetName device_get_name{nullptr};
  CuDeviceTotalMem device_total_mem{nullptr};
  CuDeviceGetAttribute device_get_attribute{nullptr};
};

Result<CudaApi> load_api(const DynamicLibrary& library) {
  CudaApi api;
  auto init = load_symbol<CuInit>(library, "cuInit");
  if (!init) {
    return std::unexpected(init.error());
  }
  api.init = *init;

  auto driver_version = load_symbol<CuDriverGetVersion>(library, "cuDriverGetVersion");
  if (!driver_version) {
    return std::unexpected(driver_version.error());
  }
  api.driver_get_version = *driver_version;

  auto device_count = load_symbol<CuDeviceGetCount>(library, "cuDeviceGetCount");
  if (!device_count) {
    return std::unexpected(device_count.error());
  }
  api.device_get_count = *device_count;

  auto device_name = load_symbol<CuDeviceGetName>(library, "cuDeviceGetName");
  if (!device_name) {
    return std::unexpected(device_name.error());
  }
  api.device_get_name = *device_name;

  auto total_mem = load_symbol<CuDeviceTotalMem>(library, "cuDeviceTotalMem_v2");
  if (!total_mem) {
    return std::unexpected(total_mem.error());
  }
  api.device_total_mem = *total_mem;

  auto attribute = load_symbol<CuDeviceGetAttribute>(library, "cuDeviceGetAttribute");
  if (!attribute) {
    return std::unexpected(attribute.error());
  }
  api.device_get_attribute = *attribute;

  return api;
}

std::string api_version_string(int version) {
  if (version <= 0) {
    return "unknown";
  }
  return std::to_string(version / 1000) + "." + std::to_string((version % 1000) / 10) + "." +
         std::to_string(version % 10);
}

std::string result_code_text(int status) {
  switch (status) {
    case kCudaErrorNoDevice:
      return "CUDA_ERROR_NO_DEVICE (100)";
    case kCudaErrorInsufficientDriver:
      return "CUDA_ERROR_INSUFFICIENT_DRIVER (35)";
    default:
      return "CUresult " + std::to_string(status);
  }
}

class CudaProbe final : public BackendProbe {
public:
  BackendId backend() const noexcept override { return BackendId::cuda; }

  BackendProbeResult probe() const override {
    BackendProbeResult result;
    result.backend = BackendId::cuda;
    result.execution = Maturity::proposed;

    const char* candidates[] = {"libcuda.so.1", "libcuda.so"};
    std::string last_error = "not attempted";

    for (const char* candidate : candidates) {
      auto library = DynamicLibrary::open(candidate);
      if (!library) {
        last_error = format(library.error());
        continue;
      }

      result.runtime_library = candidate;

      auto api = load_api(*library);
      if (!api) {
        result.availability = Availability::degraded;
        result.discovery = Maturity::partial;
        result.detail = "driver library present but unusable: " + format(api.error());
        return result;
      }

      int driver_version = 0;
      const std::string driver_text = api->driver_get_version(&driver_version) == kCudaSuccess
                                          ? api_version_string(driver_version)
                                          : std::string("unknown");

      const int init_status = api->init();
      if (init_status != kCudaSuccess) {
        result.availability = Availability::unavailable;
        result.discovery = Maturity::partial;
        result.detail =
            "cuInit failed: " + result_code_text(init_status) + "; driver API " + driver_text;
        return result;
      }

      int device_count = 0;
      if (const int status = api->device_get_count(&device_count); status != kCudaSuccess) {
        result.availability = Availability::unavailable;
        result.discovery = Maturity::partial;
        result.detail = "cuDeviceGetCount failed: " + result_code_text(status);
        return result;
      }

      if (device_count == 0) {
        result.availability = Availability::unavailable;
        result.discovery = Maturity::partial;
        result.detail = "driver loaded, no CUDA devices reported; driver API " + driver_text;
        return result;
      }

      for (int index = 0; index < device_count; ++index) {
        PhysicalDevice device;
        device.backend = BackendId::cuda;
        device.index = static_cast<std::uint32_t>(index);
        device.kind = DeviceKind::gpu;
        device.driver_version = driver_text;
        // Concurrent kernels from several processes are possible; M1 does not
        // detect MIG or MPS, so no stronger isolation is claimed.
        device.max_isolation = Isolation::shared_time_sliced;

        char name[256] = {};
        if (api->device_get_name(name, static_cast<int>(sizeof(name)), index) == kCudaSuccess) {
          device.name = name;
        } else {
          device.name = "cuda:" + std::to_string(index);
        }

        std::size_t total_memory = 0;
        if (api->device_total_mem(&total_memory, index) == kCudaSuccess) {
          device.memory_bytes = static_cast<std::uint64_t>(total_memory);
        }

        int major = 0;
        int minor = 0;
        const bool has_major =
            api->device_get_attribute(&major, kAttrComputeCapabilityMajor, index) == kCudaSuccess;
        const bool has_minor =
            api->device_get_attribute(&minor, kAttrComputeCapabilityMinor, index) == kCudaSuccess;
        if (has_major && has_minor && major > 0) {
          device.compute_capability = ComputeCapability{static_cast<std::uint32_t>(major),
                                                        static_cast<std::uint32_t>(minor)};
        }

        result.devices.push_back(std::move(device));
      }

      result.availability = Availability::available;
      result.discovery = Maturity::partial;
      result.detail = std::to_string(device_count) + " device(s); driver API " + driver_text +
                      "; MIG/MPS partitioning not detected, isolation reported as "
                      "shared_time_sliced";
      return result;
    }

    result.availability = Availability::unavailable;
    result.discovery = Maturity::partial;
    result.detail = "no CUDA driver library found: " + last_error;
    return result;
  }
};

}  // namespace

std::unique_ptr<BackendProbe> make_cuda_probe() {
  return std::make_unique<CudaProbe>();
}

}  // namespace avant
