// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/compute/operations.hpp"

#include "avant/core/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <new>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace avant::compute {
namespace {

constexpr double kPi = 3.14159265358979323846;

bool contains(const std::vector<std::string>& values, std::string_view value) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

const std::vector<std::string> kAllDtypes = {"f32", "f64", "i64", "u64"};
std::string json_array(const std::vector<std::string>& values) {
  std::ostringstream out;
  out << "[";
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (index != 0) {
      out << ", ";
    }
    out << json::quote(values[index]);
  }
  out << "]";
  return out.str();
}


OperationInfo make_info(std::string id, std::string category,
                        std::string backend, std::string semantics,
                        std::vector<std::string> parameters,
                        unsigned min_inputs, unsigned max_inputs) {
  return OperationInfo{.id = std::move(id),
                       .category = std::move(category),
                       .backend = std::move(backend),
                       .dtypes = kAllDtypes,
                       .input_types = {"tensor"},
                       .output_types = {"tensor"},
                       .semantics = std::move(semantics),
                       .parameters = std::move(parameters),
                       .min_inputs = min_inputs,
                       .max_inputs = max_inputs};
}

Status check_inputs(const std::vector<Tensor>& inputs, unsigned min_inputs,
                    unsigned max_inputs) {
  if (inputs.size() < min_inputs || inputs.size() > max_inputs) {
    return Status(StatusCode::invalid_argument,
                  "operation expects between " + std::to_string(min_inputs) +
                      " and " + std::to_string(max_inputs) + " input(s)");
  }
  for (const auto& input : inputs) {
    if (!input.valid()) {
      return Status(StatusCode::invalid_argument,
                    "operation received an invalid tensor");
    }
  }
  return Status::Ok();
}

Status check_same_dtype(const std::vector<Tensor>& inputs) {
  if (inputs.empty()) {
    return Status::Ok();
  }
  const DType dtype = inputs.front().dtype();
  for (const auto& input : inputs) {
    if (input.dtype() != dtype) {
      return Status(StatusCode::invalid_argument,
                    "operation inputs must use the same dtype");
    }
  }
  return Status::Ok();
}

Result<Tensor> make_output(const std::vector<std::uint64_t>& shape,
                           DType dtype, const BufferAllocator& allocator) {
  return Tensor::create(shape, dtype, allocator);
}

template <typename Function>
Status parallel_for(std::uint64_t count, unsigned threads,
                    avant::StopToken token, Function&& function) {
  if (count == 0) {
    return Status::Ok();
  }
  const std::uint64_t bounded =
      std::min<std::uint64_t>(count, static_cast<std::uint64_t>(256));
  const unsigned workers =
      std::max(1U, std::min<unsigned>(threads,
                                      static_cast<unsigned>(bounded)));
  if (workers == 1 || count < 2) {
    for (std::uint64_t index = 0; index < count; ++index) {
      if (token.stop_requested()) {
        return Status(StatusCode::unavailable, "operation cancelled");
      }
      function(index, index + 1);
    }
    return Status::Ok();
  }
  const std::uint64_t chunk = (count + workers - 1) / workers;
  std::vector<std::thread> workers_;
  try {
    workers_.reserve(workers);
    for (unsigned worker = 0; worker < workers; ++worker) {
      const std::uint64_t begin = static_cast<std::uint64_t>(worker) * chunk;
      const std::uint64_t end = std::min(count, begin + chunk);
      if (begin < end) {
        workers_.emplace_back([&function, begin, end, token] {
          for (std::uint64_t index = begin; index < end; ++index) {
            if (token.stop_requested()) {
              return;
            }
            function(index, index + 1);
          }
        });
      }
    }
  } catch (const std::bad_alloc&) {
    for (auto& worker : workers_) {
      worker.join();
    }
    return Status(StatusCode::resource_exhausted,
                  "host could not allocate operation worker bookkeeping");
  } catch (const std::system_error&) {
    for (auto& worker : workers_) {
      worker.join();
    }
    return Status(StatusCode::resource_exhausted,
                  "host could not create operation worker threads");
  }
  for (auto& worker : workers_) {
    worker.join();
  }
  if (token.stop_requested()) {
    return Status(StatusCode::unavailable, "operation cancelled");
  }
  return Status::Ok();
}

Status check_same_shape(const Tensor& left, const Tensor& right) {
  if (left.shape() != right.shape()) {
    return Status(StatusCode::invalid_argument,
                  "operation requires equal input shapes");
  }
  return Status::Ok();
}

Result<OperationResult> elementwise(const std::vector<Tensor>& inputs,
                                    const BufferAllocator& allocator,
                                    unsigned threads, avant::StopToken token,
                                    char operation) {
  auto shape = check_same_shape(inputs[0], inputs[1]);
  if (!shape.ok()) {
    return shape;
  }
  auto output = make_output(inputs[0].shape(), inputs[0].dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  const std::uint64_t count = inputs[0].element_count();
  const auto status = parallel_for(
      count, threads, token, [&](std::uint64_t begin, std::uint64_t end) {
        for (std::uint64_t index = begin; index < end; ++index) {
          const double left = inputs[0].get(index);
          const double right = inputs[1].get(index);
          double value = 0.0;
          switch (operation) {
            case '+':
              value = left + right;
              break;
            case '-':
              value = left - right;
              break;
            case '*':
              value = left * right;
              break;
            case '/':
              value = left / right;
              break;
          }
          output.value().set(index, value);
        }
      });
  if (!status.ok()) {
    return status;
  }
  return OperationResult{std::move(output.value()), "element-wise kernel"};
}

Result<OperationResult> unary(const std::vector<Tensor>& inputs,
                              const BufferAllocator& allocator,
                              unsigned threads, avant::StopToken token,
                              std::string_view operation) {
  auto output = make_output(inputs[0].shape(), inputs[0].dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  const std::uint64_t count = inputs[0].element_count();
  const auto status = parallel_for(
      count, threads, token, [&](std::uint64_t begin, std::uint64_t end) {
        for (std::uint64_t index = begin; index < end; ++index) {
          const double value = inputs[0].get(index);
          double result = 0.0;
          if (operation == "relu") {
            result = std::max(0.0, value);
          } else if (operation == "sigmoid") {
            result = 1.0 / (1.0 + std::exp(-value));
          } else if (operation == "tanh") {
            result = std::tanh(value);
          } else {
            result = 0.5 * value *
                     (1.0 + std::tanh(std::sqrt(2.0 / kPi) *
                                      (value + 0.044715 * value * value *
                                                   value)));
          }
          output.value().set(index, result);
        }
      });
  if (!status.ok()) {
    return status;
  }
  return OperationResult{std::move(output.value()),
                         std::string(operation) + " kernel"};
}

Result<OperationResult> scale(const std::vector<Tensor>& inputs, double factor,
                              const BufferAllocator& allocator,
                              unsigned threads, avant::StopToken token) {
  auto output = make_output(inputs[0].shape(), inputs[0].dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  const std::uint64_t count = inputs[0].element_count();
  const auto status = parallel_for(
      count, threads, token, [&](std::uint64_t begin, std::uint64_t end) {
        for (std::uint64_t index = begin; index < end; ++index) {
          output.value().set(index, inputs[0].get(index) * factor);
        }
      });
  if (!status.ok()) {
    return status;
  }
  return OperationResult{std::move(output.value()), "scale kernel"};
}

template <typename T>
void matmul_rows(const T* left, const T* right, T* output,
                 Tensor& output_tensor, std::uint64_t inner,
                 std::uint64_t columns, std::uint64_t begin,
                 std::uint64_t end) {
  thread_local std::vector<double> accumulators;
  accumulators.assign(static_cast<std::size_t>(columns), 0.0);
  for (std::uint64_t row = begin; row < end; ++row) {
    std::fill(accumulators.begin(), accumulators.end(), 0.0);
    const T* left_row = left + row * inner;
    for (std::uint64_t k = 0; k < inner; ++k) {
      const double factor = static_cast<double>(left_row[k]);
      const T* right_row = right + k * columns;
      for (std::uint64_t column = 0; column < columns; ++column) {
        accumulators[column] +=
            factor * static_cast<double>(right_row[column]);
      }
    }
    if constexpr (std::is_floating_point_v<T>) {
      T* output_row = output + row * columns;
      for (std::uint64_t column = 0; column < columns; ++column) {
        output_row[column] = static_cast<T>(accumulators[column]);
      }
    } else {
      for (std::uint64_t column = 0; column < columns; ++column) {
        output_tensor.set(row * columns + column, accumulators[column]);
      }
    }
  }
}

Result<OperationResult> matmul(const std::vector<Tensor>& inputs,
                               const BufferAllocator& allocator,
                               unsigned threads, avant::StopToken token) {
  const auto& left = inputs[0];
  const auto& right = inputs[1];
  if (left.shape().size() != 2 || right.shape().size() != 2) {
    return Status(StatusCode::invalid_argument,
                  "matmul requires two rank-2 tensors");
  }
  const std::uint64_t rows = left.shape()[0];
  const std::uint64_t inner = left.shape()[1];
  const std::uint64_t columns = right.shape()[1];
  if (right.shape()[0] != inner) {
    return Status(StatusCode::invalid_argument,
                  "matmul inner dimensions do not match");
  }
  auto output = make_output({rows, columns}, left.dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  const auto status = parallel_for(
      rows, threads, token, [&](std::uint64_t begin, std::uint64_t end) {
        switch (left.dtype()) {
          case DType::f32:
            matmul_rows(static_cast<const float*>(left.data()),
                        static_cast<const float*>(right.data()),
                        static_cast<float*>(output.value().data()),
                        output.value(), inner, columns, begin, end);
            break;
          case DType::f64:
            matmul_rows(static_cast<const double*>(left.data()),
                        static_cast<const double*>(right.data()),
                        static_cast<double*>(output.value().data()),
                        output.value(), inner, columns, begin, end);
            break;
          case DType::i64:
            matmul_rows<std::int64_t>(
                static_cast<const std::int64_t*>(left.data()),
                static_cast<const std::int64_t*>(right.data()),
                static_cast<std::int64_t*>(nullptr), output.value(), inner,
                columns, begin, end);
            break;
          case DType::u64:
            matmul_rows<std::uint64_t>(
                static_cast<const std::uint64_t*>(left.data()),
                static_cast<const std::uint64_t*>(right.data()),
                static_cast<std::uint64_t*>(nullptr), output.value(), inner,
                columns, begin, end);
            break;
        }
      });
  if (!status.ok()) {
    return status;
  }
  return OperationResult{std::move(output.value()), "matmul kernel"};
}

Result<OperationResult> softmax(const std::vector<Tensor>& inputs,
                                const BufferAllocator& allocator,
                                unsigned threads, avant::StopToken token) {
  const auto& input = inputs[0];
  if (input.shape().empty()) {
    return Status(StatusCode::invalid_argument,
                  "softmax requires at least one dimension");
  }
  const std::uint64_t axis = input.shape().back();
  if (axis == 0) {
    return Status(StatusCode::invalid_argument,
                  "softmax axis must be greater than zero");
  }
  auto output = make_output(input.shape(), input.dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  const std::uint64_t rows = input.element_count() / axis;
  const auto status = parallel_for(
      rows, threads, token, [&](std::uint64_t begin, std::uint64_t end) {
        for (std::uint64_t row = begin; row < end; ++row) {
          const std::uint64_t offset = row * axis;
          double maximum = -std::numeric_limits<double>::infinity();
          for (std::uint64_t index = 0; index < axis; ++index) {
            maximum = std::max(maximum, input.get(offset + index));
          }
          double total = 0.0;
          for (std::uint64_t index = 0; index < axis; ++index) {
            const double value =
                std::exp(input.get(offset + index) - maximum);
            output.value().set(offset + index, value);
            total += value;
          }
          for (std::uint64_t index = 0; index < axis; ++index) {
            output.value().set(offset + index,
                               output.value().get(offset + index) / total);
          }
        }
      });
  if (!status.ok()) {
    return status;
  }
  return OperationResult{std::move(output.value()), "softmax kernel"};
}

std::int64_t normalize_axis(std::int64_t axis, std::size_t rank) {
  if (axis < 0) {
    axis += static_cast<std::int64_t>(rank);
  }
  return axis;
}

std::uint64_t ravel(const std::vector<std::uint64_t>& coordinates,
                    const std::vector<std::uint64_t>& shape) {
  std::uint64_t index = 0;
  for (std::size_t dimension = 0; dimension < shape.size(); ++dimension) {
    index = index * shape[dimension] + coordinates[dimension];
  }
  return index;
}

Result<OperationResult> reduce(const std::vector<Tensor>& inputs,
                               const OperationParams& params,
                               const BufferAllocator& allocator,
                               unsigned threads, avant::StopToken token,
                               std::string_view operation) {
  (void)threads;
  const auto& input = inputs[0];
  if (input.shape().empty()) {
    return Status(StatusCode::invalid_argument,
                  "reduction requires at least one dimension");
  }
  const std::int64_t normalized =
      normalize_axis(params.axis, input.shape().size());
  if (normalized < 0 ||
      normalized >= static_cast<std::int64_t>(input.shape().size())) {
    return Status(StatusCode::invalid_argument,
                  "reduction axis is outside the tensor rank");
  }
  const auto axis = static_cast<std::size_t>(normalized);
  std::vector<std::uint64_t> output_shape;
  output_shape.reserve(input.shape().size() - 1);
  for (std::size_t dimension = 0; dimension < input.shape().size();
       ++dimension) {
    if (dimension != axis) {
      output_shape.push_back(input.shape()[dimension]);
    }
  }
  auto output = make_output(output_shape, input.dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  std::vector<double> accumulated(
      output.value().element_count(),
      operation == "reduce_max" ? -std::numeric_limits<double>::infinity()
                                : 0.0);
  std::vector<std::uint64_t> coordinates(input.shape().size(), 0);
  for (std::uint64_t index = 0; index < input.element_count(); ++index) {
    if (token.stop_requested()) {
      return Status(StatusCode::unavailable, "operation cancelled");
    }
    std::uint64_t remainder = index;
    for (std::size_t dimension = input.shape().size(); dimension > 0;
         --dimension) {
      const std::size_t current = dimension - 1;
      coordinates[current] = remainder % input.shape()[current];
      remainder /= input.shape()[current];
    }
    std::vector<std::uint64_t> output_coordinates;
    output_coordinates.reserve(output_shape.size());
    for (std::size_t dimension = 0; dimension < coordinates.size();
         ++dimension) {
      if (dimension != axis) {
        output_coordinates.push_back(coordinates[dimension]);
      }
    }
    const std::uint64_t output_index =
        ravel(output_coordinates, output_shape);
    const double value = input.get(index);
    if (operation == "reduce_max") {
      accumulated[output_index] =
          std::max(accumulated[output_index], value);
    } else {
      accumulated[output_index] += value;
    }
  }
  const double divisor =
      operation == "reduce_mean"
          ? static_cast<double>(input.shape()[axis])
          : 1.0;
  for (std::uint64_t index = 0; index < output.value().element_count();
       ++index) {
    output.value().set(index, accumulated[index] / divisor);
  }
  return OperationResult{std::move(output.value()),
                         std::string(operation) + " kernel"};
}

Result<OperationResult> layer_norm(const std::vector<Tensor>& inputs,
                                   const OperationParams& params,
                                   const BufferAllocator& allocator,
                                   unsigned threads, avant::StopToken token) {
  const auto& input = inputs[0];
  if (input.shape().empty()) {
    return Status(StatusCode::invalid_argument,
                  "layer_norm requires at least one dimension");
  }
  if (!std::isfinite(params.epsilon) || params.epsilon < 0.0) {
    return Status(StatusCode::invalid_argument,
                  "layer_norm epsilon must be a non-negative number");
  }
  const std::uint64_t width = input.shape().back();
  if (width == 0) {
    return Status(StatusCode::invalid_argument,
                  "layer_norm last dimension must be greater than zero");
  }
  if (inputs.size() > 1 && inputs[1].element_count() != width) {
    return Status(StatusCode::invalid_argument,
                  "layer_norm gamma must have the last dimension length");
  }
  if (inputs.size() > 2 && inputs[2].element_count() != width) {
    return Status(StatusCode::invalid_argument,
                  "layer_norm beta must have the last dimension length");
  }
  auto output = make_output(input.shape(), input.dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  const std::uint64_t rows = input.element_count() / width;
  const auto status = parallel_for(
      rows, threads, token, [&](std::uint64_t begin, std::uint64_t end) {
        for (std::uint64_t row = begin; row < end; ++row) {
          const std::uint64_t offset = row * width;
          double mean = 0.0;
          for (std::uint64_t index = 0; index < width; ++index) {
            mean += input.get(offset + index);
          }
          mean /= static_cast<double>(width);
          double variance = 0.0;
          for (std::uint64_t index = 0; index < width; ++index) {
            const double difference = input.get(offset + index) - mean;
            variance += difference * difference;
          }
          variance /= static_cast<double>(width);
          const double inverse = 1.0 / std::sqrt(variance + params.epsilon);
          for (std::uint64_t index = 0; index < width; ++index) {
            double value = (input.get(offset + index) - mean) * inverse;
            if (inputs.size() > 1) {
              value *= inputs[1].get(index);
            }
            if (inputs.size() > 2) {
              value += inputs[2].get(index);
            }
            output.value().set(offset + index, value);
          }
        }
      });
  if (!status.ok()) {
    return status;
  }
  return OperationResult{std::move(output.value()), "layer_norm kernel"};
}

Result<OperationResult> transpose(const std::vector<Tensor>& inputs,
                                  const BufferAllocator& allocator) {
  const auto& input = inputs[0];
  if (input.shape().size() != 2) {
    return Status(StatusCode::invalid_argument,
                  "transpose requires a rank-2 tensor");
  }
  const std::uint64_t rows = input.shape()[0];
  const std::uint64_t columns = input.shape()[1];
  auto output = make_output({columns, rows}, input.dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  for (std::uint64_t row = 0; row < rows; ++row) {
    for (std::uint64_t column = 0; column < columns; ++column) {
      output.value().set(column * rows + row,
                         input.get(row * columns + column));
    }
  }
  return OperationResult{std::move(output.value()), "transpose kernel"};
}

Result<OperationResult> reshape(const std::vector<Tensor>& inputs,
                                const OperationParams& params,
                                const BufferAllocator& allocator) {
  if (params.shape.empty()) {
    return Status(StatusCode::invalid_argument,
                  "reshape requires a non-empty target shape");
  }
  auto count = shape_element_count(params.shape);
  if (!count.ok()) {
    return count.status();
  }
  if (count.value() != inputs[0].element_count()) {
    return Status(StatusCode::invalid_argument,
                  "reshape target shape changes the element count");
  }
  auto output = make_output(params.shape, inputs[0].dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  for (std::uint64_t index = 0; index < inputs[0].element_count(); ++index) {
    output.value().set(index, inputs[0].get(index));
  }
  return OperationResult{std::move(output.value()), "reshape kernel"};
}

template <typename T>
void attention_rows(const T* query, const T* key, const T* value, T* output,
                    Tensor& output_tensor, std::uint64_t query_length,
                    std::uint64_t key_length, std::uint64_t query_width,
                    std::uint64_t value_width, double scale, bool causal,
                    std::uint64_t begin, std::uint64_t end) {
  thread_local std::vector<double> scores;
  thread_local std::vector<double> result;
  scores.assign(static_cast<std::size_t>(key_length), 0.0);
  result.assign(static_cast<std::size_t>(value_width), 0.0);
  for (std::uint64_t row_index = begin; row_index < end; ++row_index) {
    const std::uint64_t item = row_index / query_length;
    const std::uint64_t row = row_index % query_length;
    const std::uint64_t query_offset = item * query_length * query_width;
    const std::uint64_t key_offset = item * key_length * query_width;
    const std::uint64_t value_offset = item * key_length * value_width;
    const T* query_row = query + query_offset + row * query_width;

    double maximum = -std::numeric_limits<double>::infinity();
    for (std::uint64_t column = 0; column < key_length; ++column) {
      if (causal && column > row) {
        scores[column] = -std::numeric_limits<double>::infinity();
        continue;
      }
      const T* key_row = key + key_offset + column * query_width;
      double dot = 0.0;
      for (std::uint64_t k = 0; k < query_width; ++k) {
        dot += static_cast<double>(query_row[k]) *
               static_cast<double>(key_row[k]);
      }
      scores[column] = dot * scale;
      maximum = std::max(maximum, scores[column]);
    }

    double total = 0.0;
    for (std::uint64_t column = 0; column < key_length; ++column) {
      const double probability = std::exp(scores[column] - maximum);
      scores[column] = probability;
      total += probability;
    }
    for (std::uint64_t column = 0; column < key_length; ++column) {
      scores[column] /= total;
    }

    std::fill(result.begin(), result.end(), 0.0);
    for (std::uint64_t k = 0; k < key_length; ++k) {
      const double factor = scores[k];
      const T* value_row = value + value_offset + k * value_width;
      for (std::uint64_t column = 0; column < value_width; ++column) {
        result[column] += factor * static_cast<double>(value_row[column]);
      }
    }

    const std::uint64_t output_offset =
        item * query_length * value_width + row * value_width;
    if constexpr (std::is_floating_point_v<T>) {
      T* output_row = output + output_offset;
      for (std::uint64_t column = 0; column < value_width; ++column) {
        output_row[column] = static_cast<T>(result[column]);
      }
    } else {
      for (std::uint64_t column = 0; column < value_width; ++column) {
        output_tensor.set(output_offset + column, result[column]);
      }
    }
  }
}

Result<OperationResult> attention(const std::vector<Tensor>& inputs,
                                  const OperationParams& params,
                                  const BufferAllocator& allocator,
                                  unsigned threads, avant::StopToken token) {
  const auto& query = inputs[0];
  const auto& key = inputs[1];
  const auto& value = inputs[2];
  if (query.shape().size() != key.shape().size() ||
      query.shape().size() != value.shape().size() ||
      (query.shape().size() != 2 && query.shape().size() != 3)) {
    return Status(StatusCode::invalid_argument,
                  "attention requires rank-2 or rank-3 Q, K and V tensors");
  }
  const std::size_t rank = query.shape().size();
  const std::uint64_t batch = rank == 3 ? query.shape()[0] : 1;
  const std::uint64_t query_length = query.shape()[rank - 2];
  const std::uint64_t key_length = key.shape()[rank - 2];
  const std::uint64_t query_width = query.shape()[rank - 1];
  const std::uint64_t value_width = value.shape()[rank - 1];
  if (key.shape()[rank - 1] != query_width ||
      value.shape()[rank - 2] != key_length ||
      (rank == 3 &&
       (key.shape()[0] != batch || value.shape()[0] != batch))) {
    return Status(StatusCode::invalid_argument,
                  "attention Q/K/V dimensions are incompatible");
  }
  if (!std::isfinite(params.scale) || params.scale < 0.0) {
    return Status(StatusCode::invalid_argument,
                  "attention scale must be a non-negative number");
  }
  std::vector<std::uint64_t> output_shape = query.shape();
  output_shape.back() = value_width;
  auto output = make_output(output_shape, query.dtype(), allocator);
  if (!output.ok()) {
    return output.status();
  }
  const double scale =
      params.scale > 0.0 ? params.scale
                         : 1.0 / std::sqrt(static_cast<double>(query_width));
  const std::uint64_t row_count = batch * query_length;
  const auto status = parallel_for(
      row_count, threads, token, [&](std::uint64_t begin, std::uint64_t end) {
        switch (query.dtype()) {
          case DType::f32:
            attention_rows(
                static_cast<const float*>(query.data()),
                static_cast<const float*>(key.data()),
                static_cast<const float*>(value.data()),
                static_cast<float*>(output.value().data()), output.value(),
                query_length, key_length, query_width, value_width, scale,
                params.causal, begin, end);
            break;
          case DType::f64:
            attention_rows(
                static_cast<const double*>(query.data()),
                static_cast<const double*>(key.data()),
                static_cast<const double*>(value.data()),
                static_cast<double*>(output.value().data()), output.value(),
                query_length, key_length, query_width, value_width, scale,
                params.causal, begin, end);
            break;
          case DType::i64:
            attention_rows<std::int64_t>(
                static_cast<const std::int64_t*>(query.data()),
                static_cast<const std::int64_t*>(key.data()),
                static_cast<const std::int64_t*>(value.data()),
                static_cast<std::int64_t*>(nullptr), output.value(),
                query_length, key_length, query_width, value_width, scale,
                params.causal, begin, end);
            break;
          case DType::u64:
            attention_rows<std::uint64_t>(
                static_cast<const std::uint64_t*>(query.data()),
                static_cast<const std::uint64_t*>(key.data()),
                static_cast<const std::uint64_t*>(value.data()),
                static_cast<std::uint64_t*>(nullptr), output.value(),
                query_length, key_length, query_width, value_width, scale,
                params.causal, begin, end);
            break;
        }
      });
  if (!status.ok()) {
    return status;
  }
  return OperationResult{std::move(output.value()),
                         "scaled dot-product attention kernel"};
}

}  // namespace

const std::vector<ComponentInfo>& component_catalog() {
  static const std::vector<ComponentInfo> catalog = {
      {"matrix", "cpu-matmul",
       {"matmul"},
       kAllDtypes,
       "Dense matrix multiplication. The legacy cpu-matmul path is an "
       "integer-only reference implementation."},
      {"tensor", "cpu-kernel",
       {"matmul", "attention", "layer_norm", "softmax", "gelu"},
       kAllDtypes,
       "Tensor operations for matrix products, attention and normalization."},
      {"vector", "cpu-kernel",
       {"add", "subtract", "multiply", "divide", "relu", "sigmoid", "tanh",
        "gelu", "scale", "vector_add", "vector_scale"},
       kAllDtypes,
       "Element-wise and activation operations over tensor storage."},
      {"reduction", "cpu-kernel",
       {"reduce_sum", "reduce_mean", "reduce_max"},
       kAllDtypes,
       "Axis reductions over tensor storage."},
      {"transform", "cpu-kernel",
       {"transpose", "reshape"},
       kAllDtypes,
       "Layout transforms over tensor storage."},
      {"parallel", "cpu-matmul",
       {"matmul"},
       kAllDtypes,
       "Parallel CPU matrix multiplication; a scheduling shape, not a "
       "separate instruction set."},
      {"general", "cpu-kernel",
       {"matmul", "add", "reduce_sum", "transpose"},
       kAllDtypes,
       "General-purpose CPU unit that can execute a small cross-category "
       "operation set."},
      {"specialized", "cpu-kernel",
       {"attention", "layer_norm", "softmax"},
       kAllDtypes,
       "Logical fused-attention specialization. It dispatches the same "
       "measured CPU kernels; the kind describes composition, not a distinct "
       "instruction set."},
  };
  return catalog;
}

std::string operation_catalog_json() {
  std::ostringstream out;
  out << "{\n  \"schema\": \"avant.operations/v1\",\n  \"operations\": [\n";
  const auto& operations = operation_catalog();
  for (std::size_t index = 0; index < operations.size(); ++index) {
    const auto& operation = operations[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(operation.id) << ",\n";
    out << "      \"category\": " << json::quote(operation.category) << ",\n";
    out << "      \"backend\": " << json::quote(operation.backend) << ",\n";
    out << "      \"dtypes\": " << json_array(operation.dtypes) << ",\n";
    out << "      \"input_types\": " << json_array(operation.input_types)
        << ",\n";
    out << "      \"output_types\": " << json_array(operation.output_types)
        << ",\n";
    out << "      \"semantics\": " << json::quote(operation.semantics) << ",\n";
    out << "      \"parameters\": "
        << json_array(operation.parameters) << "\n";
    out << "    }" << (index + 1 == operations.size() ? "" : ",") << "\n";
  }
  out << "  ]\n}\n";
  return out.str();
}

std::string component_catalog_json() {
  std::ostringstream out;
  out << "{\n  \"schema\": \"avant.components/v1\",\n  \"components\": [\n";
  const auto& components = component_catalog();
  for (std::size_t index = 0; index < components.size(); ++index) {
    const auto& component = components[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(component.id) << ",\n";
    out << "      \"execution\": " << json::quote(component.execution) << ",\n";
    out << "      \"operations\": "
        << json_array(component.operations) << ",\n";
    out << "      \"dtypes\": " << json_array(component.dtypes) << ",\n";
    out << "      \"detail\": " << json::quote(component.detail) << "\n";
    out << "    }" << (index + 1 == components.size() ? "" : ",") << "\n";
  }
  out << "  ]\n}\n";
  return out.str();
}

const std::vector<OperationInfo>& operation_catalog() {
  static const std::vector<OperationInfo> catalog = {
      make_info("matmul", "tensor", "cpu-matmul",
                "Rank-2 matrix multiplication with deterministic CPU "
                "accumulation.",
                {}, 2, 2),
      make_info("add", "elementwise", "cpu-kernel",
                "Element-wise addition of two equal-shaped tensors.", {}, 2,
                2),
      make_info("subtract", "elementwise", "cpu-kernel",
                "Element-wise subtraction of two equal-shaped tensors.", {}, 2,
                2),
      make_info("multiply", "elementwise", "cpu-kernel",
                "Element-wise multiplication of two equal-shaped tensors.", {},
                2, 2),
      make_info("divide", "elementwise", "cpu-kernel",
                "Element-wise division of two equal-shaped tensors.", {}, 2,
                2),
      make_info("relu", "activation", "cpu-kernel",
                "Element-wise rectified linear unit.", {}, 1, 1),
      make_info("sigmoid", "activation", "cpu-kernel",
                "Element-wise logistic sigmoid.", {}, 1, 1),
      make_info("tanh", "activation", "cpu-kernel",
                "Element-wise hyperbolic tangent.", {}, 1, 1),
      make_info("gelu", "activation", "cpu-kernel",
                "Element-wise Gaussian error linear unit using the tanh "
                "approximation.",
                {}, 1, 1),
      make_info("softmax", "reduction", "cpu-kernel",
                "Numerically stable softmax over the last tensor dimension.",
                {}, 1, 1),
      make_info("reduce_sum", "reduction", "cpu-kernel",
                "Sum reduction over the selected axis.", {"axis"}, 1, 1),
      make_info("reduce_mean", "reduction", "cpu-kernel",
                "Mean reduction over the selected axis.", {"axis"}, 1, 1),
      make_info("reduce_max", "reduction", "cpu-kernel",
                "Maximum reduction over the selected axis.", {"axis"}, 1, 1),
      make_info("layer_norm", "normalization", "cpu-kernel",
                "Layer normalization over the last dimension with optional "
                "gamma and beta tensors.",
                {"epsilon"}, 1, 3),
      make_info("transpose", "transform", "cpu-kernel",
                "Rank-2 matrix transpose.", {}, 1, 1),
      make_info("reshape", "transform", "cpu-kernel",
                "Reinterpret a tensor with a compatible target shape.",
                {"shape"}, 1, 1),
      make_info("scale", "vector", "cpu-kernel",
                "Multiply every element by a scalar parameter.", {"scale"}, 1,
                1),
      make_info("vector_add", "vector", "cpu-kernel",
                "Vector addition alias for element-wise add.", {}, 2, 2),
      make_info("vector_scale", "vector", "cpu-kernel",
                "Vector scaling alias for scale.", {"scale"}, 1, 1),
      make_info("attention", "transformer", "cpu-kernel",
                "Scaled dot-product attention over rank-2 or batched rank-3 "
                "Q, K and V tensors, with optional causal masking.",
                {"scale", "causal"}, 3, 3),
  };
  return catalog;
}

const OperationInfo* find_operation_info(std::string_view id) {
  const auto& catalog = operation_catalog();
  const auto match = std::find_if(
      catalog.begin(), catalog.end(),
      [id](const OperationInfo& item) { return item.id == id; });
  return match == catalog.end() ? nullptr : &*match;
}

bool operation_supports_dtype(std::string_view id, std::string_view dtype) {
  const OperationInfo* info = find_operation_info(id);
  if (info == nullptr) {
    return false;
  }
  const auto parsed = parse_dtype(dtype);
  return parsed.ok() &&
         contains(info->dtypes, dtype_name(parsed.value()));
}

bool unit_kind_supports_operation(std::string_view unit_kind,
                                  std::string_view operation) {
  for (const auto& component : component_catalog()) {
    if (component.id == unit_kind) {
      return contains(component.operations, operation);
    }
  }
  return false;
}

Result<OperationResult> execute_operation(
    std::string_view operation, const std::vector<Tensor>& inputs,
    const OperationParams& params, unsigned threads, avant::StopToken token,
    const BufferAllocator& allocator) {
  const OperationInfo* info = find_operation_info(operation);
  if (info == nullptr) {
    return Status(StatusCode::not_found,
                  "operation '" + std::string(operation) +
                      "' is not registered");
  }
  auto checked = check_inputs(inputs, info->min_inputs, info->max_inputs);
  if (!checked.ok()) {
    return checked;
  }
  auto same_dtype = check_same_dtype(inputs);
  if (!same_dtype.ok()) {
    return same_dtype;
  }
  if (threads == 0) {
    return Status(StatusCode::invalid_argument,
                  "operation threads must be greater than zero");
  }
  if (token.stop_requested()) {
    return Status(StatusCode::unavailable, "operation cancelled");
  }

  if (operation == "matmul") {
    return matmul(inputs, allocator, threads, token);
  }
  if (operation == "add" || operation == "vector_add") {
    return elementwise(inputs, allocator, threads, token, '+');
  }
  if (operation == "subtract") {
    return elementwise(inputs, allocator, threads, token, '-');
  }
  if (operation == "multiply") {
    return elementwise(inputs, allocator, threads, token, '*');
  }
  if (operation == "divide") {
    return elementwise(inputs, allocator, threads, token, '/');
  }
  if (operation == "relu" || operation == "sigmoid" || operation == "tanh" ||
      operation == "gelu") {
    return unary(inputs, allocator, threads, token, operation);
  }
  if (operation == "scale" || operation == "vector_scale") {
    return scale(inputs, params.scale, allocator, threads, token);
  }
  if (operation == "softmax") {
    return softmax(inputs, allocator, threads, token);
  }
  if (operation == "reduce_sum" || operation == "reduce_mean" ||
      operation == "reduce_max") {
    return reduce(inputs, params, allocator, threads, token, operation);
  }
  if (operation == "layer_norm") {
    return layer_norm(inputs, params, allocator, threads, token);
  }
  if (operation == "transpose") {
    return transpose(inputs, allocator);
  }
  if (operation == "reshape") {
    return reshape(inputs, params, allocator);
  }
  if (operation == "attention") {
    return attention(inputs, params, allocator, threads, token);
  }
  return Status(StatusCode::unsupported,
                "operation '" + std::string(operation) +
                    "' has no CPU kernel in this build");
}

}  // namespace avant::compute
