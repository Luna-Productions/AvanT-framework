// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/backends/probes.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "avant/host.hpp"

namespace avant {
namespace {

class HostCpuProbe final : public BackendProbe {
public:
  BackendId backend() const noexcept override { return BackendId::host_cpu; }

  BackendProbeResult probe() const override {
    const HostInfo host = probe_host();

    BackendProbeResult result;
    result.backend = BackendId::host_cpu;
    result.availability = Availability::available;
    result.discovery = host.discovery;
    result.execution = Maturity::proposed;
    result.detail = host.notes.empty() ? "host CPU inventory" : host.notes;

    PhysicalDevice device;
    device.backend = BackendId::host_cpu;
    device.index = 0;
    device.kind = DeviceKind::cpu;
    device.name = host.cpu.model.empty() ? "host cpu" : host.cpu.model;
    device.memory_bytes = host.memory.total_bytes;
    // The OS scheduler shares the CPU with every other process; AvanT cannot
    // reserve cores exclusively, so no stronger isolation is reported.
    device.max_isolation = Isolation::shared_time_sliced;
    result.devices.push_back(std::move(device));

    return result;
  }
};

}  // namespace

std::vector<std::unique_ptr<BackendProbe>> make_default_probes() {
  std::vector<std::unique_ptr<BackendProbe>> probes;
  probes.push_back(make_host_cpu_probe());
  probes.push_back(make_cuda_probe());
  probes.push_back(make_hip_probe());
  probes.push_back(make_vulkan_probe());
  return probes;
}

std::unique_ptr<BackendProbe> make_host_cpu_probe() {
  return std::make_unique<HostCpuProbe>();
}

}  // namespace avant
