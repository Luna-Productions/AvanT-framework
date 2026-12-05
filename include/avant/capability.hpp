// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace avant {

// How far a capability has progressed, independent of whether the host can
// use it right now. Availability is a separate axis (see Availability).
enum class Maturity : std::uint8_t {
  implemented,
  partial,
  proposed,
  research,
  not_feasible,
};

enum class Availability : std::uint8_t {
  available,
  degraded,
  unavailable,
  unknown,
};

std::string_view to_string(Maturity maturity) noexcept;
std::string_view to_string(Availability availability) noexcept;

// A capability record is a public claim. "implemented" requires evidence that
// can be reproduced: a test name or a measurement protocol. Tests enforce that
// rule, so the ledger cannot drift from the code without failing CI.
struct CapabilityRecord {
  std::string_view id;
  std::string_view summary;
  Maturity maturity;
  std::string_view evidence;
};

std::span<const CapabilityRecord> capability_ledger() noexcept;

const CapabilityRecord* find_capability(std::string_view id) noexcept;

}  // namespace avant
