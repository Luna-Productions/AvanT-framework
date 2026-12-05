// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <cstddef>
#include <set>
#include <string>

#include "avant/backend.hpp"
#include "avant/backends/probes.hpp"

AVANT_TEST("backends.default_set") {
  auto probes = avant::make_default_probes();
  AVANT_CHECK_EQ(probes.size(), std::size_t{4});

  std::set<std::string> seen;
  for (const auto& probe : probes) {
    const auto result = probe->probe();
    AVANT_CHECK(result.backend == probe->backend());
    AVANT_CHECK(seen.insert(std::string(avant::to_string(result.backend))).second);
    AVANT_CHECK(!result.detail.empty());

    // M1 invariant: discovery is implemented, execution is not.
    AVANT_CHECK(result.execution == avant::Maturity::proposed);
    if (result.availability == avant::Availability::unavailable) {
      AVANT_CHECK(result.devices.empty());
    }
    if (result.availability == avant::Availability::available) {
      AVANT_CHECK(result.discovery != avant::Maturity::proposed);
    }
  }
}

AVANT_TEST("backends.cuda_absent_reports_unavailable") {
  const auto probe = avant::make_cuda_probe();
  const auto result = probe->probe();

  if (result.availability == avant::Availability::unavailable) {
    AVANT_CHECK(result.devices.empty());
    AVANT_CHECK(!result.detail.empty());
    AVANT_CHECK(result.execution == avant::Maturity::proposed);
  } else {
    // On a CUDA host the discovery path must have produced at least one device.
    AVANT_CHECK(result.availability == avant::Availability::available);
    AVANT_CHECK(!result.devices.empty());
    for (const auto& device : result.devices) {
      AVANT_CHECK(device.kind == avant::DeviceKind::gpu);
      AVANT_CHECK(device.backend == avant::BackendId::cuda);
      AVANT_CHECK(!device.name.empty());
    }
  }
}

AVANT_TEST("backends.hip_absent_reports_unavailable") {
  const auto probe = avant::make_hip_probe();
  const auto result = probe->probe();

  if (result.availability == avant::Availability::unavailable) {
    AVANT_CHECK(result.devices.empty());
    AVANT_CHECK(!result.detail.empty());
  } else {
    AVANT_CHECK(result.availability == avant::Availability::available);
    AVANT_CHECK(!result.devices.empty());
  }
}

AVANT_TEST("backends.vulkan_presence_only") {
  const auto probe = avant::make_vulkan_probe();
  const auto result = probe->probe();

  if (result.availability == avant::Availability::available) {
    // Presence is not capability: M1 must not report Vulkan devices.
    AVANT_CHECK(result.devices.empty());
    AVANT_CHECK(result.detail.find("not implemented") != std::string::npos);
  } else {
    AVANT_CHECK(!result.detail.empty());
  }
}
