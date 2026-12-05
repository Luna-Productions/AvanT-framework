// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/session.hpp"

#include <exception>
#include <string>
#include <utility>

#include "avant/capability.hpp"
#include "avant/host.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

constexpr std::string_view kBoundaries[] = {
    "AvanT does not create physical CPUs, GPUs, RAM or VRAM; it configures and allocates "
    "existing hardware.",
    "Logical devices are quotas over a physical device, not additional hardware capacity.",
    "RAM is never reported as VRAM, and device memory is never reported as host memory.",
    "Simulated or modelled results are labelled simulated and are never reported as hardware "
    "measurements.",
    "Each backend reports execution maturity; 'proposed' means AvanT cannot run work on it yet.",
};

}  // namespace

std::string_view to_string(SessionState state) noexcept {
  switch (state) {
    case SessionState::created:
      return "created";
    case SessionState::probing:
      return "probing";
    case SessionState::ready:
      return "ready";
    case SessionState::closed:
      return "closed";
  }
  return "unknown";
}

Session::Session() : probes_(make_default_probes()) {}

Session::~Session() {
  close();
}

Status Session::probe() {
  std::lock_guard<std::mutex> lock(mutex_);

  if (state_ == SessionState::closed) {
    return fail(ErrorCode::unavailable, "session is closed");
  }
  if (state_ == SessionState::ready) {
    return {};
  }

  state_ = SessionState::probing;

  try {
    Report report;
    report.avant_version = std::string(kVersionString);
    report.release_stage = std::string(kReleaseStage);
    report.build = std::string(build_info());
    report.generated_at_utc = utc_timestamp();
    report.host = probe_host();

    for (const auto& probe : probes_) {
      try {
        report.backends.push_back(probe->probe());
      } catch (const std::exception& error) {
        BackendProbeResult failed;
        failed.backend = probe->backend();
        failed.availability = Availability::unknown;
        failed.discovery = Maturity::partial;
        failed.execution = Maturity::proposed;
        failed.detail = std::string("probe failed: ") + error.what();
        report.backends.push_back(std::move(failed));
      }
    }

    const auto ledger = capability_ledger();
    report.capabilities.assign(ledger.begin(), ledger.end());
    for (const auto boundary : kBoundaries) {
      report.boundaries.emplace_back(boundary);
    }

    report_ = std::move(report);
    state_ = SessionState::ready;
    return {};
  } catch (const std::exception& error) {
    state_ = SessionState::created;
    return fail(ErrorCode::internal, "discovery failed", error.what());
  }
}

Result<Report> Session::report() const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (state_ != SessionState::ready) {
    return fail(ErrorCode::unavailable, "report is only available after a successful probe",
                std::string(to_string(state_)));
  }
  return report_;
}

SessionState Session::state() const noexcept {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_;
}

void Session::close() noexcept {
  std::lock_guard<std::mutex> lock(mutex_);
  state_ = SessionState::closed;
  report_ = Report{};
}

}  // namespace avant
