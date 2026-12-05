// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <mutex>

#include "avant/core/result.hpp"

namespace avant {

class ReservationLease;

struct ReservationSnapshot {
  double reserved_cpu_cores = 0.0;
  std::uint64_t reserved_memory_bytes = 0;
  std::uint64_t acquisitions = 0;
};

// A process-local reservation book. It prevents conflicting executions in one
// process only. It is not a machine-wide or distributed reservation service.
class ReservationBook {
 public:
  [[nodiscard]] static ReservationBook& process_wide();

  [[nodiscard]] Result<ReservationLease> acquire(
      double cpu_cores, std::uint64_t memory_bytes, double cpu_capacity,
      std::uint64_t memory_capacity);

  [[nodiscard]] ReservationSnapshot snapshot() const;
  [[nodiscard]] static constexpr const char* scope() noexcept {
    return "process-local";
  }

 private:
  friend class ReservationLease;
  void release(double cpu_cores, std::uint64_t memory_bytes) noexcept;

  mutable std::mutex mutex_;
  double reserved_cpu_cores_ = 0.0;
  std::uint64_t reserved_memory_bytes_ = 0;
  std::uint64_t acquisitions_ = 0;
};

// RAII lease. Every termination path in the runtime releases it by destruction.
class ReservationLease {
 public:
  ReservationLease() = default;
  ReservationLease(ReservationBook* book, double cpu_cores,
                   std::uint64_t memory_bytes) noexcept;
  ReservationLease(ReservationLease&& other) noexcept;
  ReservationLease& operator=(ReservationLease&& other) noexcept;
  ReservationLease(const ReservationLease&) = delete;
  ReservationLease& operator=(const ReservationLease&) = delete;
  ~ReservationLease();

  [[nodiscard]] bool active() const noexcept { return book_ != nullptr; }
  [[nodiscard]] double cpu_cores() const noexcept { return cpu_cores_; }
  [[nodiscard]] std::uint64_t memory_bytes() const noexcept {
    return memory_bytes_;
  }
  [[nodiscard]] static constexpr const char* scope() noexcept {
    return ReservationBook::scope();
  }

  void reset() noexcept;

 private:
  ReservationBook* book_ = nullptr;
  double cpu_cores_ = 0.0;
  std::uint64_t memory_bytes_ = 0;
};

}  // namespace avant
