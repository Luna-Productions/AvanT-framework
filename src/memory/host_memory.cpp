// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/memory/host_memory.hpp"

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace avant {

struct HostMemoryState {
  mutable std::mutex mutex;
  std::uint64_t limit_bytes = 0;
  std::uint64_t current_bytes = 0;
  std::uint64_t peak_bytes = 0;
  std::uint64_t allocation_count = 0;
};

std::string_view memory_domain_name(MemoryDomain domain) noexcept {
  switch (domain) {
    case MemoryDomain::host_ram:
      return "host_ram";
    case MemoryDomain::pinned_host:
      return "pinned_host";
    case MemoryDomain::device:
      return "device_memory";
    case MemoryDomain::unified:
      return "unified_memory";
    case MemoryDomain::peer:
      return "peer_memory";
  }
  return "unknown";
}

HostAllocation::HostAllocation(void* data, std::uint64_t size,
                               std::size_t alignment,
                               std::shared_ptr<HostMemoryState> state) noexcept
    : data_(data), size_(size), alignment_(alignment), state_(std::move(state)) {}

HostAllocation::HostAllocation(HostAllocation&& other) noexcept
    : data_(std::exchange(other.data_, nullptr)),
      size_(std::exchange(other.size_, 0)),
      alignment_(std::exchange(other.alignment_, 0)),
      state_(std::move(other.state_)) {}

HostAllocation& HostAllocation::operator=(HostAllocation&& other) noexcept {
  if (this != &other) {
    reset();
    data_ = std::exchange(other.data_, nullptr);
    size_ = std::exchange(other.size_, 0);
    alignment_ = std::exchange(other.alignment_, 0);
    state_ = std::move(other.state_);
  }
  return *this;
}

HostAllocation::~HostAllocation() { reset(); }

void HostAllocation::reset() noexcept {
  if (data_ == nullptr) {
    state_.reset();
    return;
  }
  if (state_) {
    std::lock_guard lock(state_->mutex);
    state_->current_bytes =
        state_->current_bytes >= size_ ? state_->current_bytes - size_ : 0;
  }
  ::operator delete(data_, std::align_val_t(alignment_));
  data_ = nullptr;
  size_ = 0;
  alignment_ = 0;
  state_.reset();
}

Result<HostMemoryEngine> HostMemoryEngine::create(std::uint64_t limit_bytes) {
  if (limit_bytes == 0) {
    return Status(StatusCode::invalid_argument,
                  "host memory limit must be greater than zero");
  }
  auto state = std::make_shared<HostMemoryState>();
  state->limit_bytes = limit_bytes;
  return HostMemoryEngine(std::move(state));
}

Result<HostAllocation> HostMemoryEngine::allocate(
    std::uint64_t bytes, std::size_t alignment) const {
  if (bytes == 0) {
    return Status(StatusCode::invalid_argument,
                  "allocation size must be greater than zero");
  }
  if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
    return Status(StatusCode::invalid_argument,
                  "alignment must be a power of two");
  }
  if (alignment > 4096) {
    return Status(StatusCode::invalid_argument,
                  "alignment above 4096 bytes is not supported");
  }
  if (bytes > std::numeric_limits<std::size_t>::max()) {
    return Status(StatusCode::resource_exhausted,
                  "allocation size does not fit the platform size type");
  }
  if (!state_) {
    return Status(StatusCode::unavailable,
                  "memory engine has no accounting state");
  }

  {
    std::lock_guard lock(state_->mutex);
    if (bytes > state_->limit_bytes ||
        state_->current_bytes > state_->limit_bytes - bytes) {
      return Status(StatusCode::resource_exhausted,
                    "host memory allocation would exceed the engine limit");
    }
    state_->current_bytes += bytes;
    state_->peak_bytes = std::max(state_->peak_bytes, state_->current_bytes);
    ++state_->allocation_count;
  }

  void* data = nullptr;
  try {
    data = ::operator new(static_cast<std::size_t>(bytes),
                          std::align_val_t(alignment));
  } catch (const std::bad_alloc&) {
    std::lock_guard lock(state_->mutex);
    state_->current_bytes =
        state_->current_bytes >= bytes ? state_->current_bytes - bytes : 0;
    state_->allocation_count =
        state_->allocation_count > 0 ? state_->allocation_count - 1 : 0;
    return Status(StatusCode::resource_exhausted,
                  "host allocator could not satisfy the allocation");
  }
  return HostAllocation(data, bytes, alignment, state_);
}

MemoryStats HostMemoryEngine::stats() const {
  if (!state_) {
    return {};
  }
  std::lock_guard lock(state_->mutex);
  return MemoryStats{state_->limit_bytes, state_->current_bytes,
                     state_->peak_bytes, state_->allocation_count};
}

std::uint64_t HostMemoryEngine::limit_bytes() const {
  if (!state_) {
    return 0;
  }
  std::lock_guard lock(state_->mutex);
  return state_->limit_bytes;
}

}  // namespace avant
