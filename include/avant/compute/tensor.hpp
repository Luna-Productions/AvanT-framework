// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "avant/core/result.hpp"
#include "avant/memory/host_memory.hpp"

namespace avant::compute {

enum class DType { f32, f64, i64, u64 };

[[nodiscard]] const char* dtype_name(DType dtype) noexcept;
[[nodiscard]] Result<DType> parse_dtype(std::string_view name);
[[nodiscard]] std::uint64_t dtype_size(DType dtype) noexcept;
[[nodiscard]] bool dtype_is_integer(DType dtype) noexcept;

// Allocates raw bytes for a tensor. The construction layer supplies an
// allocator backed by a compiled memory space; the compute layer never
// invents capacity.
using BufferAllocator = std::function<Result<HostAllocation>(std::uint64_t)>;

[[nodiscard]] Result<std::uint64_t> shape_element_count(
    const std::vector<std::uint64_t>& shape);
[[nodiscard]] std::string shape_to_string(
    const std::vector<std::uint64_t>& shape);

// A typed, host-backed multidimensional tensor. Storage is an aligned
// HostAllocation, so its lifetime is real and accounted by the memory engine
// that produced it. Copies share the allocation; operations create new
// tensors through an explicit allocator.
class Tensor {
 public:
  Tensor() = default;

  [[nodiscard]] static Result<Tensor> create(
      const std::vector<std::uint64_t>& shape, DType dtype,
      const BufferAllocator& allocator);
  [[nodiscard]] static Result<Tensor> from_values(
      const std::vector<std::uint64_t>& shape, DType dtype,
      const std::vector<double>& values, const BufferAllocator& allocator);
  [[nodiscard]] static Result<Tensor> zeros(
      const std::vector<std::uint64_t>& shape, DType dtype,
      const BufferAllocator& allocator);

  [[nodiscard]] bool valid() const noexcept {
    return storage_ != nullptr && storage_->valid();
  }
  [[nodiscard]] DType dtype() const noexcept { return dtype_; }
  [[nodiscard]] const std::vector<std::uint64_t>& shape() const noexcept {
    return shape_;
  }
  [[nodiscard]] std::uint64_t element_count() const noexcept {
    return element_count_;
  }
  [[nodiscard]] std::uint64_t bytes() const noexcept { return bytes_; }
  [[nodiscard]] const void* data() const noexcept {
    return storage_ == nullptr ? nullptr : storage_->data();
  }
  [[nodiscard]] void* data() noexcept {
    return storage_ == nullptr ? nullptr : storage_->data();
  }

  [[nodiscard]] double get(std::uint64_t index) const noexcept;
  void set(std::uint64_t index, double value) noexcept;
  [[nodiscard]] std::vector<double> values() const;
  [[nodiscard]] std::uint64_t checksum() const noexcept;

 private:
  Tensor(std::vector<std::uint64_t> shape, DType dtype,
         std::uint64_t element_count, std::uint64_t bytes,
         std::shared_ptr<HostAllocation> storage);

  std::vector<std::uint64_t> shape_;
  DType dtype_ = DType::f64;
  std::uint64_t element_count_ = 0;
  std::uint64_t bytes_ = 0;
  std::shared_ptr<HostAllocation> storage_;
};

}  // namespace avant::compute
