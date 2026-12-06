// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/compute/tensor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <sstream>
#include <utility>

namespace avant::compute {

const char* dtype_name(DType dtype) noexcept {
  switch (dtype) {
    case DType::f32:
      return "f32";
    case DType::f64:
      return "f64";
    case DType::i64:
      return "i64";
    case DType::u64:
      return "u64";
  }
  return "unknown";
}

Result<DType> parse_dtype(std::string_view name) {
  if (name == "f32" || name == "float32") {
    return DType::f32;
  }
  if (name == "f64" || name == "float64" || name == "double") {
    return DType::f64;
  }
  if (name == "i64" || name == "int64") {
    return DType::i64;
  }
  if (name == "u64" || name == "uint64") {
    return DType::u64;
  }
  return Status(StatusCode::invalid_argument,
                "unknown tensor dtype '" + std::string(name) + "'");
}

std::uint64_t dtype_size(DType dtype) noexcept {
  switch (dtype) {
    case DType::f32:
      return sizeof(float);
    case DType::f64:
      return sizeof(double);
    case DType::i64:
      return sizeof(std::int64_t);
    case DType::u64:
      return sizeof(std::uint64_t);
  }
  return 0;
}

bool dtype_is_integer(DType dtype) noexcept {
  return dtype == DType::i64 || dtype == DType::u64;
}

Result<std::uint64_t> shape_element_count(
    const std::vector<std::uint64_t>& shape) {
  std::uint64_t count = 1;
  for (const std::uint64_t dimension : shape) {
    if (dimension == 0) {
      return Status(StatusCode::invalid_argument,
                    "tensor dimensions must be greater than zero");
    }
    if (count > std::numeric_limits<std::uint64_t>::max() / dimension) {
      return Status(StatusCode::resource_exhausted,
                    "tensor shape overflows the element count range");
    }
    count *= dimension;
  }
  return count;
}

std::string shape_to_string(const std::vector<std::uint64_t>& shape) {
  std::ostringstream out;
  out << "[";
  for (std::size_t index = 0; index < shape.size(); ++index) {
    if (index != 0) {
      out << ",";
    }
    out << shape[index];
  }
  out << "]";
  return out.str();
}

Tensor::Tensor(std::vector<std::uint64_t> shape, DType dtype,
               std::uint64_t element_count, std::uint64_t bytes,
               std::shared_ptr<HostAllocation> storage)
    : shape_(std::move(shape)),
      dtype_(dtype),
      element_count_(element_count),
      bytes_(bytes),
      storage_(std::move(storage)) {}

Result<Tensor> Tensor::create(const std::vector<std::uint64_t>& shape,
                              DType dtype,
                              const BufferAllocator& allocator) {
  if (!allocator) {
    return Status(StatusCode::invalid_argument,
                  "tensor allocation requires a buffer allocator");
  }
  const std::uint64_t element_size = dtype_size(dtype);
  if (element_size == 0) {
    return Status(StatusCode::invalid_argument,
                  "tensor dtype is not supported");
  }
  auto count = shape_element_count(shape);
  if (!count.ok()) {
    return count.status();
  }
  if (count.value() >
      std::numeric_limits<std::uint64_t>::max() / element_size) {
    return Status(StatusCode::resource_exhausted,
                  "tensor byte size overflows the supported range");
  }
  const std::uint64_t bytes = count.value() * element_size;
  auto allocation = allocator(bytes);
  if (!allocation.ok()) {
    return allocation.status();
  }
  if (allocation.value().size() < bytes) {
    return Status(StatusCode::resource_exhausted,
                  "tensor allocator returned a buffer that is too small");
  }
  std::memset(allocation.value().data(), 0, static_cast<std::size_t>(bytes));
  auto storage =
      std::make_shared<HostAllocation>(std::move(allocation.value()));
  return Tensor(shape, dtype, count.value(), bytes, std::move(storage));
}

Result<Tensor> Tensor::from_values(const std::vector<std::uint64_t>& shape,
                                   DType dtype,
                                   const std::vector<double>& values,
                                   const BufferAllocator& allocator) {
  auto count = shape_element_count(shape);
  if (!count.ok()) {
    return count.status();
  }
  if (values.size() != count.value()) {
    return Status(StatusCode::invalid_argument,
                  "tensor value count does not match its shape");
  }
  auto tensor = create(shape, dtype, allocator);
  if (!tensor.ok()) {
    return tensor.status();
  }
  for (std::uint64_t index = 0; index < tensor.value().element_count();
       ++index) {
    tensor.value().set(index, values[static_cast<std::size_t>(index)]);
  }
  return tensor;
}

Result<Tensor> Tensor::zeros(const std::vector<std::uint64_t>& shape,
                             DType dtype, const BufferAllocator& allocator) {
  return create(shape, dtype, allocator);
}

double Tensor::get(std::uint64_t index) const noexcept {
  if (!valid() || index >= element_count_) {
    return 0.0;
  }
  switch (dtype_) {
    case DType::f32:
      return static_cast<double>(
          static_cast<const float*>(data())[index]);
    case DType::f64:
      return static_cast<const double*>(data())[index];
    case DType::i64:
      return static_cast<double>(
          static_cast<const std::int64_t*>(data())[index]);
    case DType::u64:
      return static_cast<double>(
          static_cast<const std::uint64_t*>(data())[index]);
  }
  return 0.0;
}

void Tensor::set(std::uint64_t index, double value) noexcept {
  if (!valid() || index >= element_count_) {
    return;
  }
  switch (dtype_) {
    case DType::f32:
      static_cast<float*>(data())[index] = static_cast<float>(value);
      return;
    case DType::f64:
      static_cast<double*>(data())[index] = value;
      return;
    case DType::i64: {
      if (!std::isfinite(value)) {
        static_cast<std::int64_t*>(data())[index] = 0;
        return;
      }
      const double rounded = std::round(value);
      const double low = static_cast<double>(
          std::numeric_limits<std::int64_t>::min());
      const double high = std::nextafter(
          static_cast<double>(std::numeric_limits<std::int64_t>::max()), 0.0);
      static_cast<std::int64_t*>(data())[index] =
          static_cast<std::int64_t>(std::clamp(rounded, low, high));
      return;
    }
    case DType::u64: {
      if (!std::isfinite(value)) {
        static_cast<std::uint64_t*>(data())[index] = 0;
        return;
      }
      const double rounded = std::round(value);
      const double high = std::nextafter(
          static_cast<double>(std::numeric_limits<std::uint64_t>::max()), 0.0);
      static_cast<std::uint64_t*>(data())[index] =
          rounded <= 0.0
              ? 0
              : static_cast<std::uint64_t>(std::min(rounded, high));
      return;
    }
  }
}

std::vector<double> Tensor::values() const {
  std::vector<double> result;
  result.reserve(static_cast<std::size_t>(element_count_));
  for (std::uint64_t index = 0; index < element_count_; ++index) {
    result.push_back(get(index));
  }
  return result;
}

std::uint64_t Tensor::checksum() const noexcept {
  if (!valid()) {
    return 0;
  }
  const auto* bytes = static_cast<const unsigned char*>(data());
  std::uint64_t hash = 14695981039346656037ULL;
  for (std::uint64_t index = 0; index < bytes_; ++index) {
    hash ^= bytes[index];
    hash *= 1099511628211ULL;
  }
  return hash;
}

}  // namespace avant::compute
