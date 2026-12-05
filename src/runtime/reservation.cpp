// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/runtime/reservation.hpp"

#include <cmath>
#include <utility>

namespace avant {
namespace {
constexpr double kEpsilon = 1e-9;
}

ReservationBook& ReservationBook::process_wide() {
  static ReservationBook book;
  return book;
}

Result<ReservationLease> ReservationBook::acquire(
    double cpu_cores, std::uint64_t memory_bytes, double cpu_capacity,
    std::uint64_t memory_capacity) {
  if (!std::isfinite(cpu_cores) || cpu_cores <= 0.0) {
    return Status(StatusCode::invalid_argument,
                  "reservation CPU must be a finite value greater than zero");
  }
  if (memory_bytes == 0) {
    return Status(StatusCode::invalid_argument,
                  "reservation memory must be greater than zero");
  }
  if (!std::isfinite(cpu_capacity) || cpu_capacity <= 0.0) {
    return Status(StatusCode::unavailable,
                  "effective CPU capacity is unknown");
  }
  if (memory_capacity == 0) {
    return Status(StatusCode::unavailable,
                  "effective memory capacity is unknown");
  }

  std::lock_guard lock(mutex_);
  if (reserved_cpu_cores_ + cpu_cores > cpu_capacity + kEpsilon) {
    return Status(StatusCode::resource_exhausted,
                  "process-local CPU reservation would exceed effective capacity");
  }
  if (memory_bytes > memory_capacity ||
      reserved_memory_bytes_ > memory_capacity - memory_bytes) {
    return Status(
        StatusCode::resource_exhausted,
        "process-local memory reservation would exceed effective capacity");
  }
  reserved_cpu_cores_ += cpu_cores;
  reserved_memory_bytes_ += memory_bytes;
  ++acquisitions_;
  return ReservationLease(this, cpu_cores, memory_bytes);
}

ReservationSnapshot ReservationBook::snapshot() const {
  std::lock_guard lock(mutex_);
  return ReservationSnapshot{reserved_cpu_cores_, reserved_memory_bytes_,
                             acquisitions_};
}

void ReservationBook::release(double cpu_cores,
                              std::uint64_t memory_bytes) noexcept {
  std::lock_guard lock(mutex_);
  reserved_cpu_cores_ =
      reserved_cpu_cores_ >= cpu_cores ? reserved_cpu_cores_ - cpu_cores : 0.0;
  reserved_memory_bytes_ = reserved_memory_bytes_ >= memory_bytes
                               ? reserved_memory_bytes_ - memory_bytes
                               : 0;
}

ReservationLease::ReservationLease(ReservationBook* book, double cpu_cores,
                                   std::uint64_t memory_bytes) noexcept
    : book_(book), cpu_cores_(cpu_cores), memory_bytes_(memory_bytes) {}

ReservationLease::ReservationLease(ReservationLease&& other) noexcept
    : book_(std::exchange(other.book_, nullptr)),
      cpu_cores_(std::exchange(other.cpu_cores_, 0.0)),
      memory_bytes_(std::exchange(other.memory_bytes_, 0)) {}

ReservationLease& ReservationLease::operator=(ReservationLease&& other) noexcept {
  if (this != &other) {
    reset();
    book_ = std::exchange(other.book_, nullptr);
    cpu_cores_ = std::exchange(other.cpu_cores_, 0.0);
    memory_bytes_ = std::exchange(other.memory_bytes_, 0);
  }
  return *this;
}

ReservationLease::~ReservationLease() { reset(); }

void ReservationLease::reset() noexcept {
  if (book_ != nullptr) {
    book_->release(cpu_cores_, memory_bytes_);
    book_ = nullptr;
    cpu_cores_ = 0.0;
    memory_bytes_ = 0;
  }
}

}  // namespace avant
