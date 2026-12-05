// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <cstdint>
#include <string>

#include "avant/device.hpp"

namespace {

constexpr std::uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;

avant::PhysicalDevice make_gpu(avant::Isolation max_isolation) {
  avant::PhysicalDevice device;
  device.backend = avant::BackendId::cuda;
  device.index = 0;
  device.kind = avant::DeviceKind::gpu;
  device.name = "test gpu";
  device.memory_bytes = 16ULL * kGiB;
  device.max_isolation = max_isolation;
  return device;
}

avant::LogicalDevice make_logical(std::string name, std::uint64_t memory_bytes,
                                  double compute_fraction, avant::Isolation isolation) {
  avant::LogicalDevice device;
  device.name = std::move(name);
  device.backend = avant::BackendId::cuda;
  device.physical_index = 0;
  device.quota.memory_bytes = memory_bytes;
  device.quota.compute_fraction = compute_fraction;
  device.isolation = isolation;
  return device;
}

}  // namespace

AVANT_TEST("device_catalog.rejects_overcommit") {
  avant::DeviceCatalog catalog;
  catalog.add_physical(make_gpu(avant::Isolation::shared_sm_percentage));

  AVANT_CHECK(catalog
                  .add_logical(make_logical("slice-a", 8ULL * kGiB, 0.5,
                                            avant::Isolation::shared_sm_percentage))
                  .has_value());
  AVANT_CHECK_EQ(catalog.committed_memory_bytes(avant::BackendId::cuda, 0), 8ULL * kGiB);
  AVANT_CHECK_EQ(catalog.committed_compute_fraction(avant::BackendId::cuda, 0), 0.5);

  AVANT_CHECK(catalog
                  .add_logical(make_logical("slice-b", 8ULL * kGiB, 0.5,
                                            avant::Isolation::shared_sm_percentage))
                  .has_value());

  const auto third =
      catalog.add_logical(make_logical("slice-c", 1, 0.5, avant::Isolation::shared_sm_percentage));
  AVANT_CHECK(!third.has_value());
  AVANT_CHECK(third.error().code == avant::ErrorCode::resource_exhausted);
  AVANT_CHECK(third.error().message.find("oversubscribes") != std::string::npos);
  AVANT_CHECK_EQ(catalog.logical_devices().size(), std::size_t{2});

  auto unknown = make_logical("slice-d", 1, 0.1, avant::Isolation::shared_sm_percentage);
  unknown.backend = avant::BackendId::hip;
  const auto missing = catalog.add_logical(unknown);
  AVANT_CHECK(!missing.has_value());
  AVANT_CHECK(missing.error().code == avant::ErrorCode::not_found);

  const auto duplicate =
      catalog.add_logical(make_logical("slice-a", 1, 0.1, avant::Isolation::shared_sm_percentage));
  AVANT_CHECK(!duplicate.has_value());
  AVANT_CHECK(duplicate.error().code == avant::ErrorCode::invalid_argument);

  const auto zero_memory =
      catalog.add_logical(make_logical("zero", 0, 0.1, avant::Isolation::shared_sm_percentage));
  AVANT_CHECK(!zero_memory.has_value());
  AVANT_CHECK(zero_memory.error().code == avant::ErrorCode::invalid_argument);

  const auto bad_fraction = catalog.add_logical(
      make_logical("bad-fraction", 1, 1.5, avant::Isolation::shared_sm_percentage));
  AVANT_CHECK(!bad_fraction.has_value());
  AVANT_CHECK(bad_fraction.error().code == avant::ErrorCode::invalid_argument);

  const auto empty_name =
      catalog.add_logical(make_logical("", 1, 0.1, avant::Isolation::shared_sm_percentage));
  AVANT_CHECK(!empty_name.has_value());
  AVANT_CHECK(empty_name.error().code == avant::ErrorCode::invalid_argument);
}

AVANT_TEST("device_catalog.isolation_required") {
  avant::DeviceCatalog partitioned;
  partitioned.add_physical(make_gpu(avant::Isolation::shared_sm_percentage));

  const auto exclusive =
      partitioned.add_logical(make_logical("exclusive", kGiB, 0.5, avant::Isolation::exclusive));
  AVANT_CHECK(!exclusive.has_value());
  AVANT_CHECK(exclusive.error().code == avant::ErrorCode::not_supported);
  AVANT_CHECK(exclusive.error().message.find("exclusive") != std::string::npos);

  AVANT_CHECK(
      partitioned.add_logical(make_logical("sm", kGiB, 0.5, avant::Isolation::shared_sm_percentage))
          .has_value());
  AVANT_CHECK(
      partitioned.add_logical(make_logical("weak", kGiB, 0.1, avant::Isolation::none)).has_value());

  avant::DeviceCatalog time_sliced;
  time_sliced.add_physical(make_gpu(avant::Isolation::shared_time_sliced));
  AVANT_CHECK(
      time_sliced.add_logical(make_logical("ts-a", kGiB, 0.8, avant::Isolation::shared_time_sliced))
          .has_value());
  // Time slicing may overlap compute, but still may not oversubscribe memory.
  AVANT_CHECK(
      time_sliced.add_logical(make_logical("ts-b", kGiB, 0.8, avant::Isolation::shared_time_sliced))
          .has_value());
  const auto over_memory = time_sliced.add_logical(
      make_logical("ts-c", 15ULL * kGiB, 0.1, avant::Isolation::shared_time_sliced));
  AVANT_CHECK(!over_memory.has_value());
  AVANT_CHECK(over_memory.error().code == avant::ErrorCode::resource_exhausted);
}
