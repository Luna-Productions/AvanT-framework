// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "avant/backend.hpp"
#include "avant/error.hpp"
#include "avant/report.hpp"

namespace avant {

enum class SessionState {
  created,
  probing,
  ready,
  closed,
};

std::string_view to_string(SessionState state) noexcept;

// Owns one discovery pass over the host and its backends.
//
// M1 contract: probe() is single-flight and may be called from any thread;
// report() returns a copy so callers never hold a reference into the session.
class Session {
public:
  Session();
  ~Session();

  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  Status probe();

  Result<Report> report() const;

  SessionState state() const noexcept;

  void close() noexcept;

private:
  mutable std::mutex mutex_;
  SessionState state_{SessionState::created};
  std::vector<std::unique_ptr<BackendProbe>> probes_;
  Report report_;
};

}  // namespace avant
