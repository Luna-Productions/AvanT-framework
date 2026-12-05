// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <cstddef>
#include <string>

#include "avant/session.hpp"

AVANT_TEST("session.lifecycle") {
  avant::Session session;
  AVANT_CHECK(session.state() == avant::SessionState::created);

  const auto early = session.report();
  AVANT_CHECK(!early.has_value());
  AVANT_CHECK(early.error().code == avant::ErrorCode::unavailable);

  AVANT_CHECK(session.probe().has_value());
  AVANT_CHECK(session.state() == avant::SessionState::ready);

  const auto report = session.report();
  AVANT_CHECK(report.has_value());
  AVANT_CHECK_EQ(report->avant_version, std::string("0.1.0"));
  AVANT_CHECK_EQ(report->release_stage, std::string("foundation"));
  AVANT_CHECK(!report->build.empty());
  AVANT_CHECK_EQ(report->backends.size(), std::size_t{4});
  AVANT_CHECK(!report->capabilities.empty());
  AVANT_CHECK_EQ(report->boundaries.size(), std::size_t{5});
  AVANT_CHECK(report->logical_devices.empty());

  // Repeated probes are idempotent.
  AVANT_CHECK(session.probe().has_value());
  AVANT_CHECK(session.state() == avant::SessionState::ready);

  session.close();
  AVANT_CHECK(session.state() == avant::SessionState::closed);
  AVANT_CHECK(!session.report().has_value());
  AVANT_CHECK(!session.probe().has_value());
}
