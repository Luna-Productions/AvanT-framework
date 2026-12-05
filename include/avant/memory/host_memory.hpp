// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>

#include "avant/core/result.hpp"

namespace avant {

enum class MemoryDomain { host_ram, pinned_host, device, unified, peer };

[[nodiscard]] std::string_view memory_domain_name(MemoryDomain domain) noexcept;

struct MemoryStats {
  std::uint64_t limit_bytes = 0;
  std::uint64_t current_bytes = 0;
  std::uint64_t peak_bytes = 0;
  std::uint64_t allocation_count = 0;
};

struct HostMemoryState;
class HostMemoryEngine;

// Move-only RAII ownership of one aligned host allocation. Destruction returns
// the bytes to the engine that produced it.
class HostAllocation {
 public:
  HostAllocation() = default;
  HostAllocation(HostAllocation&& other) noexcept;
  HostAllocation& operator=(HostAllocation&& other) noexcept;
  HostAllocation(const HostAllocation&) = delete;
  HostAllocation& operator=(const HostAllocation&) = delete;
  ~HostAllocation();

  [[nodiscard]] void* data() noexcept { return data_; }
  [[nodiscard]] const void* data() const noexcept { return data_; }
  [[nodiscard]] std::uint64_t size() const noexcept { return size_; }
  [[nodiscard]] std::size_t alignment() const noexcept { return alignment_; }
  [[nodiscard]] bool valid() const noexcept { return data_ != nullptr; }
  explicit operator bool() const noexcept { return valid(); }

  template <typename T>
  [[nodiscard]] T* as() noexcept {
    return static_cast<T*>(data_);
  }

  template <typename T>
  [[nodiscard]] const T* as() const noexcept {
    return static_cast<const T*>(data_);
  }

  void reset() noexcept;

 private:
  friend class HostMemoryEngine;
  HostAllocation(void* data, std::uint64_t size, std::size_t alignment,
                 std::shared_ptr<HostMemoryState> state) noexcept;

  void* data_ = nullptr;
  std::uint64_t size_ = 0;
  std::size_t alignment_ = 0;
  std::shared_ptr<HostMemoryState> state_;
};

// Real host-memory allocator with current and peak accounting. It never
// emulates device or pinned memory; those domains stay unavailable until a
// backend implements them.
class HostMemoryEngine {
 public:
  [[nodiscard]] static Result<HostMemoryEngine> create(
      std::uint64_t limit_bytes);
  [[nodiscard]] Result<HostAllocation> allocate(
      std::uint64_t bytes, std::size_t alignment = 64) const;

  [[nodiscard]] MemoryStats stats() const;
  [[nodiscard]] std::uint64_t limit_bytes() const;
  [[nodiscard]] MemoryDomain domain() const noexcept { return MemoryDomain::host_ram; }

 private:
  explicit HostMemoryEngine(std::shared_ptr<HostMemoryState> state)
      : state_(std::move(state)) {}

  std::shared_ptr<HostMemoryState> state_;
};

}  // namespace avant
