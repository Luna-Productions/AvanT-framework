// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/compute/graph.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <deque>
#include <iomanip>
#include <limits>
#include <map>
#include <mutex>
#include <new>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/version.hpp"

namespace avant::compute {
namespace {

constexpr std::uint64_t kReportedValues = 64;

Result<std::string> required_string(const json::Value& object,
                                    std::string_view name) {
  const json::Value* value = object.find(name);
  if (value == nullptr || !value->is_string() || value->string.empty()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) +
                      "' must be a non-empty string");
  }
  return value->string;
}

Result<std::string> optional_string(const json::Value& object,
                                    std::string_view name,
                                    std::string fallback) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return fallback;
  }
  if (!value->is_string() || value->string.empty()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) +
                      "' must be a non-empty string");
  }
  return value->string;
}

Result<std::vector<std::uint64_t>> parse_shape(const json::Value& object,
                                               std::string_view name) {
  const json::Value* value = object.find(name);
  if (value == nullptr || !value->is_array()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be an array");
  }
  std::vector<std::uint64_t> shape;
  for (const auto& dimension : value->array) {
    if (!dimension.is_number() || dimension.number <= 0.0 ||
        std::floor(dimension.number) != dimension.number ||
        dimension.number >= 18446744073709551616.0) {
      return Status(StatusCode::invalid_argument,
                    "tensor dimensions must be positive integers");
    }
    shape.push_back(static_cast<std::uint64_t>(dimension.number));
  }
  return shape;
}

Result<std::vector<double>> parse_values(const json::Value& object,
                                         std::string_view name) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return std::vector<double>{};
  }
  if (!value->is_array()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be an array");
  }
  std::vector<double> values;
  values.reserve(value->array.size());
  for (const auto& item : value->array) {
    if (!item.is_number()) {
      return Status(StatusCode::invalid_argument,
                    "tensor values must be numbers");
    }
    values.push_back(item.number);
  }
  return values;
}

Result<OperationParams> parse_params(const json::Value& node) {
  OperationParams params;
  const json::Value* value = node.find("params");
  if (value == nullptr) {
    return params;
  }
  if (!value->is_object()) {
    return Status(StatusCode::invalid_argument,
                  "node params must be an object");
  }
  const json::Value* axis = value->find("axis");
  if (axis != nullptr) {
    const double min_axis = static_cast<double>(
        std::numeric_limits<std::int64_t>::min());
    const double max_axis = std::nextafter(
        static_cast<double>(std::numeric_limits<std::int64_t>::max()), 0.0);
    if (!axis->is_number() || std::floor(axis->number) != axis->number ||
        axis->number < min_axis || axis->number > max_axis) {
      return Status(StatusCode::invalid_argument,
                    "node axis must be an integer");
    }
    params.axis = static_cast<std::int64_t>(axis->number);
  }
  const json::Value* epsilon = value->find("epsilon");
  if (epsilon != nullptr) {
    if (!epsilon->is_number() || !std::isfinite(epsilon->number) ||
        epsilon->number < 0.0) {
      return Status(StatusCode::invalid_argument,
                    "node epsilon must be a non-negative number");
    }
    params.epsilon = epsilon->number;
  }
  const json::Value* scale = value->find("scale");
  if (scale != nullptr) {
    if (!scale->is_number()) {
      return Status(StatusCode::invalid_argument,
                    "node scale must be a number");
    }
    params.scale = scale->number;
  }
  const json::Value* causal = value->find("causal");
  if (causal != nullptr) {
    if (!causal->is_boolean()) {
      return Status(StatusCode::invalid_argument,
                    "node causal must be a boolean");
    }
    params.causal = causal->boolean;
  }
  if (value->find("shape") != nullptr) {
    auto shape = parse_shape(*value, "shape");
    if (!shape.ok()) {
      return shape.status();
    }
    params.shape = std::move(shape.value());
  }
  return params;
}

}  // namespace

Result<ComputeGraph> parse_compute_graph(std::string_view text) {
  auto document = json::parse(text);
  if (!document.ok()) {
    return document.status();
  }
  if (!document.value().is_object()) {
    return Status(StatusCode::invalid_argument,
                  "workload document must be a JSON object");
  }
  const auto& root = document.value();
  const json::Value* schema = root.find("schema");
  if (schema == nullptr || !schema->is_string() ||
      schema->string != kWorkloadSchema) {
    return Status(StatusCode::invalid_argument,
                  "workload schema must be '" + std::string(kWorkloadSchema) +
                      "'");
  }
  ComputeGraph graph;
  graph.schema = std::string(kWorkloadSchema);
  auto id = optional_string(root, "id", "workload");
  if (!id.ok()) {
    return id.status();
  }
  graph.id = id.value();

  const json::Value* inputs = root.find("inputs");
  if (inputs == nullptr || !inputs->is_array() || inputs->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "workload requires a non-empty 'inputs' array");
  }
  std::vector<std::string> identifiers;
  for (const auto& item : inputs->array) {
    if (!item.is_object()) {
      return Status(StatusCode::invalid_argument,
                    "each workload input must be an object");
    }
    GraphInput input;
    auto input_id = required_string(item, "id");
    if (!input_id.ok()) {
      return input_id.status();
    }
    input.id = input_id.value();
    if (std::find(identifiers.begin(), identifiers.end(), input.id) !=
        identifiers.end()) {
      return Status(StatusCode::invalid_argument,
                    "duplicate workload identifier '" + input.id + "'");
    }
    identifiers.push_back(input.id);
    auto shape = parse_shape(item, "shape");
    if (!shape.ok()) {
      return shape.status();
    }
    input.shape = std::move(shape.value());
    auto dtype = required_string(item, "dtype");
    if (!dtype.ok()) {
      return dtype.status();
    }
    auto parsed_dtype = parse_dtype(dtype.value());
    if (!parsed_dtype.ok()) {
      return parsed_dtype.status();
    }
    input.dtype = parsed_dtype.value();
    auto values = parse_values(item, "values");
    if (!values.ok()) {
      return values.status();
    }
    input.values = std::move(values.value());
    if (!input.values.empty()) {
      auto expected = shape_element_count(input.shape);
      if (!expected.ok()) {
        return expected.status();
      }
      if (input.values.size() != expected.value()) {
        return Status(StatusCode::invalid_argument,
                      "input '" + input.id + "' has " +
                          std::to_string(input.values.size()) +
                          " value(s) for a shape with " +
                          std::to_string(expected.value()) +
                          " element(s)");
      }
    }
    graph.inputs.push_back(std::move(input));
  }

  const json::Value* nodes = root.find("nodes");
  if (nodes == nullptr || !nodes->is_array() || nodes->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "workload requires a non-empty 'nodes' array");
  }
  for (const auto& item : nodes->array) {
    if (!item.is_object()) {
      return Status(StatusCode::invalid_argument,
                    "each workload node must be an object");
    }
    GraphNode node;
    auto node_id = required_string(item, "id");
    if (!node_id.ok()) {
      return node_id.status();
    }
    node.id = node_id.value();
    if (std::find(identifiers.begin(), identifiers.end(), node.id) !=
        identifiers.end()) {
      return Status(StatusCode::invalid_argument,
                    "duplicate workload identifier '" + node.id + "'");
    }
    identifiers.push_back(node.id);
    auto operation = required_string(item, "operation");
    if (!operation.ok()) {
      return operation.status();
    }
    node.operation = operation.value();
    const json::Value* node_inputs = item.find("inputs");
    if (node_inputs == nullptr || !node_inputs->is_array() ||
        node_inputs->array.empty()) {
      return Status(StatusCode::invalid_argument,
                    "node '" + node.id +
                        "' requires a non-empty 'inputs' array");
    }
    for (const auto& input : node_inputs->array) {
      if (!input.is_string() || input.string.empty()) {
        return Status(StatusCode::invalid_argument,
                      "node inputs must be non-empty strings");
      }
      node.inputs.push_back(input.string);
    }
    auto params = parse_params(item);
    if (!params.ok()) {
      return params.status();
    }
    node.params = params.value();
    auto unit = optional_string(item, "unit", "");
    if (!unit.ok()) {
      return unit.status();
    }
    node.unit = std::move(unit.value());
    auto memory_space = optional_string(item, "memory_space", "");
    if (!memory_space.ok()) {
      return memory_space.status();
    }
    node.memory_space = std::move(memory_space.value());
    graph.nodes.push_back(std::move(node));
  }

  const json::Value* outputs = root.find("outputs");
  if (outputs == nullptr) {
    graph.outputs.push_back(graph.nodes.back().id);
  } else {
    if (!outputs->is_array() || outputs->array.empty()) {
      return Status(StatusCode::invalid_argument,
                    "workload outputs must be a non-empty array");
    }
    for (const auto& item : outputs->array) {
      if (!item.is_string() || item.string.empty()) {
        return Status(StatusCode::invalid_argument,
                      "workload outputs must be non-empty strings");
      }
      if (std::find(graph.outputs.begin(), graph.outputs.end(),
                    item.string) != graph.outputs.end()) {
        return Status(StatusCode::invalid_argument,
                      "duplicate workload output '" + item.string + "'");
      }
      graph.outputs.push_back(item.string);
    }
  }
  for (const auto& output : graph.outputs) {
    if (std::find(identifiers.begin(), identifiers.end(), output) ==
        identifiers.end()) {
      return Status(StatusCode::invalid_argument,
                    "workload output '" + output +
                        "' does not reference an input or node");
    }
  }
  for (const auto& node : graph.nodes) {
    for (const auto& input : node.inputs) {
      if (std::find(identifiers.begin(), identifiers.end(), input) ==
          identifiers.end()) {
        return Status(StatusCode::invalid_argument,
                      "node '" + node.id + "' references unknown input '" +
                          input + "'");
      }
    }
  }
  return graph;
}

namespace {

void write_shape(std::ostringstream& out,
                 const std::vector<std::uint64_t>& shape) {
  out << "[";
  for (std::size_t index = 0; index < shape.size(); ++index) {
    if (index != 0) {
      out << ",";
    }
    out << shape[index];
  }
  out << "]";
}

void write_number(std::ostringstream& out, double value) {
  if (!std::isfinite(value)) {
    out << "null";
    return;
  }
  out << std::setprecision(17) << value;
}

void write_params(std::ostringstream& out, const OperationParams& params) {
  out << "{\"axis\":" << params.axis << ",\"epsilon\":";
  write_number(out, params.epsilon);
  out << ",\"scale\":";
  write_number(out, params.scale);
  out << ",\"causal\":" << (params.causal ? "true" : "false")
      << ",\"shape\":";
  write_shape(out, params.shape);
  out << "}";
}

}  // namespace

std::string to_json(const ComputeGraph& graph) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(graph.schema) << ",\n";
  out << "  \"id\": " << json::quote(graph.id) << ",\n";
  out << "  \"inputs\": [\n";
  for (std::size_t index = 0; index < graph.inputs.size(); ++index) {
    const auto& input = graph.inputs[index];
    out << "    {\"id\": " << json::quote(input.id) << ",\"shape\": ";
    write_shape(out, input.shape);
    out << ",\"dtype\": " << json::quote(dtype_name(input.dtype))
        << ",\"values\": [";
    for (std::size_t value = 0; value < input.values.size(); ++value) {
      if (value != 0) {
        out << ",";
      }
      write_number(out, input.values[value]);
    }
    out << "]}" << (index + 1 == graph.inputs.size() ? "\n" : ",\n");
  }
  out << "  ],\n  \"nodes\": [\n";
  for (std::size_t index = 0; index < graph.nodes.size(); ++index) {
    const auto& node = graph.nodes[index];
    out << "    {\"id\": " << json::quote(node.id)
        << ",\"operation\": " << json::quote(node.operation)
        << ",\"inputs\": " << json::array(node.inputs);
    if (!node.unit.empty()) {
      out << ",\"unit\":" << json::quote(node.unit);
    }
    if (!node.memory_space.empty()) {
      out << ",\"memory_space\":" << json::quote(node.memory_space);
    }
    out << ",\"params\": ";
    write_params(out, node.params);
    out << "}" << (index + 1 == graph.nodes.size() ? "\n" : ",\n");
  }
  out << "  ],\n  \"outputs\": " << json::array(graph.outputs) << "\n}\n";
  return out.str();
}

namespace {

std::vector<double> benchmark_values(std::uint64_t count,
                                     std::uint64_t seed) {
  std::vector<double> values;
  values.reserve(static_cast<std::size_t>(count));
  for (std::uint64_t index = 0; index < count; ++index) {
    values.push_back(static_cast<double>((index * 17 + seed) % 97 + 1));
  }
  return values;
}

GraphInput benchmark_input(std::string id, std::uint64_t size,
                           DType dtype, std::uint64_t seed) {
  GraphInput input;
  input.id = std::move(id);
  input.shape = {size, size};
  input.dtype = dtype;
  input.values = benchmark_values(size * size, seed);
  return input;
}

}  // namespace

Result<ComputeGraph> make_benchmark_graph(std::string_view operation,
                                          std::string_view dtype,
                                          unsigned size) {
  if (size < 2) {
    return Status(StatusCode::invalid_argument,
                  "benchmark size must be at least 2");
  }
  if (size > kMaxBenchmarkMatrixSize) {
    return Status(StatusCode::invalid_argument,
                  "benchmark size exceeds the supported maximum of " +
                      std::to_string(kMaxBenchmarkMatrixSize));
  }
  auto parsed_dtype = parse_dtype(dtype);
  if (!parsed_dtype.ok()) {
    return parsed_dtype.status();
  }
  if (find_operation_info(operation) == nullptr) {
    return Status(StatusCode::not_found,
                  "operation '" + std::string(operation) +
                      "' is not registered");
  }
  ComputeGraph graph;
  graph.schema = std::string(kWorkloadSchema);
  graph.id = std::string("benchmark-") + std::string(operation);
  const std::uint64_t dimension = size;
  GraphNode node;
  node.id = "node:0";
  node.operation = std::string(operation);

  if (operation == "matmul") {
    graph.inputs = {benchmark_input("a", dimension, parsed_dtype.value(), 3),
                    benchmark_input("b", dimension, parsed_dtype.value(), 5)};
    node.inputs = {"a", "b"};
  } else if (operation == "add" || operation == "subtract" ||
             operation == "multiply" || operation == "divide" ||
             operation == "vector_add") {
    graph.inputs = {benchmark_input("a", dimension, parsed_dtype.value(), 3),
                    benchmark_input("b", dimension, parsed_dtype.value(), 5)};
    node.inputs = {"a", "b"};
  } else if (operation == "attention") {
    graph.inputs = {benchmark_input("q", dimension, parsed_dtype.value(), 3),
                    benchmark_input("k", dimension, parsed_dtype.value(), 5),
                    benchmark_input("v", dimension, parsed_dtype.value(), 7)};
    node.inputs = {"q", "k", "v"};
  } else if (operation == "layer_norm") {
    graph.inputs = {benchmark_input("a", dimension, parsed_dtype.value(), 3)};
    node.inputs = {"a"};
    node.params.epsilon = 1e-5;
  } else if (operation == "reduce_sum" || operation == "reduce_mean" ||
             operation == "reduce_max") {
    graph.inputs = {benchmark_input("a", dimension, parsed_dtype.value(), 3)};
    node.inputs = {"a"};
    node.params.axis = 1;
  } else if (operation == "reshape") {
    graph.inputs = {benchmark_input("a", dimension, parsed_dtype.value(), 3)};
    node.inputs = {"a"};
    node.params.shape = {dimension, dimension};
  } else if (operation == "scale" || operation == "vector_scale") {
    graph.inputs = {benchmark_input("a", dimension, parsed_dtype.value(), 3)};
    node.inputs = {"a"};
    node.params.scale = 1.5;
  } else {
    graph.inputs = {benchmark_input("a", dimension, parsed_dtype.value(), 3)};
    node.inputs = {"a"};
  }
  graph.nodes.push_back(std::move(node));
  graph.outputs = {graph.nodes.front().id};
  return graph;
}

namespace {

std::uint64_t cpu_time_us(std::clock_t start, std::clock_t finish) {
  if (start == static_cast<std::clock_t>(-1) ||
      finish == static_cast<std::clock_t>(-1) || finish < start) {
    return 0;
  }
  const double seconds =
      static_cast<double>(finish - start) / static_cast<double>(CLOCKS_PER_SEC);
  return static_cast<std::uint64_t>(seconds * 1'000'000.0);
}

Result<std::vector<std::size_t>> topological_order(const ComputeGraph& graph) {
  std::map<std::string, std::size_t, std::less<>> node_index;
  for (std::size_t index = 0; index < graph.nodes.size(); ++index) {
    if (!node_index.emplace(graph.nodes[index].id, index).second) {
      return Status(StatusCode::invalid_argument,
                    "duplicate workload node '" + graph.nodes[index].id + "'");
    }
  }
  std::vector<std::vector<std::size_t>> outgoing(graph.nodes.size());
  std::vector<std::size_t> indegree(graph.nodes.size(), 0);
  for (std::size_t index = 0; index < graph.nodes.size(); ++index) {
    for (const auto& input : graph.nodes[index].inputs) {
      const auto dependency = node_index.find(input);
      if (dependency == node_index.end()) {
        continue;
      }
      outgoing[dependency->second].push_back(index);
      ++indegree[index];
    }
  }
  std::vector<std::size_t> ready;
  for (std::size_t index = 0; index < indegree.size(); ++index) {
    if (indegree[index] == 0) {
      ready.push_back(index);
    }
  }
  std::vector<std::size_t> order;
  while (!ready.empty()) {
    const std::size_t current = ready.front();
    ready.erase(ready.begin());
    order.push_back(current);
    for (const std::size_t next : outgoing[current]) {
      if (--indegree[next] == 0) {
        ready.push_back(next);
      }
    }
  }
  if (order.size() != graph.nodes.size()) {
    return Status(StatusCode::invalid_argument,
                  "workload graph contains a dependency cycle");
  }
  return order;
}

TensorReport tensor_report(std::string id, const Tensor& tensor) {
  TensorReport report;
  report.id = std::move(id);
  report.dtype = dtype_name(tensor.dtype());
  report.shape = tensor.shape();
  report.bytes = tensor.bytes();
  report.checksum = tensor.checksum();
  const std::uint64_t reported =
      std::min<std::uint64_t>(tensor.element_count(), kReportedValues);
  report.values.reserve(static_cast<std::size_t>(reported));
  for (std::uint64_t index = 0; index < reported; ++index) {
    report.values.push_back(tensor.get(index));
  }
  report.values_truncated = tensor.element_count() > reported;
  return report;
}

}  // namespace

Result<GraphExecutionReport> execute_graph(const ComputeGraph& graph,
                                           const GraphExecutionContext& context,
                                           std::stop_token token) {
  if (!context.allocate) {
    return Status(StatusCode::invalid_argument,
                  "graph execution requires a tensor allocator");
  }
  if (!context.select_unit && !context.select_placement) {
    return Status(StatusCode::invalid_argument,
                  "graph execution requires a processing-unit selector or a "
                  "node-placement selector");
  }
  if (context.threads == 0) {
    return Status(StatusCode::invalid_argument,
                  "graph execution requires at least one worker thread");
  }
  if (context.timeout_ms >
      static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
    return Status(StatusCode::invalid_argument,
                  "graph timeout exceeds the supported duration range");
  }
  if (graph.inputs.empty() || graph.nodes.empty() || graph.outputs.empty()) {
    return Status(StatusCode::invalid_argument,
                  "graph requires inputs, nodes and outputs");
  }
  std::map<std::string, bool, std::less<>> identifiers;
  for (const auto& input : graph.inputs) {
    if (!identifiers.emplace(input.id, true).second) {
      return Status(StatusCode::invalid_argument,
                    "duplicate workload identifier '" + input.id + "'");
    }
  }
  for (const auto& node : graph.nodes) {
    if (!identifiers.emplace(node.id, true).second) {
      return Status(StatusCode::invalid_argument,
                    "duplicate workload identifier '" + node.id + "'");
    }
    if (node.operation.empty() || node.inputs.empty()) {
      return Status(StatusCode::invalid_argument,
                    "node '" + node.id +
                        "' requires an operation and at least one input");
    }
  }
  for (const auto& node : graph.nodes) {
    for (const auto& input : node.inputs) {
      if (identifiers.find(input) == identifiers.end()) {
        return Status(StatusCode::invalid_argument,
                      "node '" + node.id + "' references unknown input '" +
                          input + "'");
      }
    }
  }
  for (const auto& output : graph.outputs) {
    if (identifiers.find(output) == identifiers.end()) {
      return Status(StatusCode::invalid_argument,
                    "workload output '" + output +
                        "' does not reference an input or node");
    }
  }
  auto order = topological_order(graph);
  if (!order.ok()) {
    return order.status();
  }

  GraphExecutionReport report;
  report.schema = std::string(kWorkloadExecutionSchema);
  report.workload = graph.id;
  report.device_id = context.device_id;
  report.device_kind = context.device_kind;
  report.backend = context.backend;
  report.provenance = context.provenance;
  report.execution_class = context.execution_class;
  report.queue_id = context.queue_id;
  report.memory_space = context.memory_space;
  report.software_emulation = context.software_emulation;
  report.state = ExecutionState::running;
  report.started_at = utc_now_iso8601();
  report.threads = context.threads;
  report.timeout_ms = context.timeout_ms;
  report.node_count = graph.nodes.size();
  report.warnings.push_back(
      "Tensor storage is allocated through the compiled memory space; "
      "intermediate tensors are released when their last consumer completes.");

  std::stop_source internal;
  std::stop_callback external_callback(token,
                                       [&internal] { internal.request_stop(); });
  std::atomic<bool> timeout_fired{false};
  std::jthread timer;
  if (context.timeout_ms > 0) {
    try {
      timer = std::jthread(
          [&internal, &timeout_fired, context](std::stop_token stop) {
            const auto deadline = std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(context.timeout_ms);
            while (!stop.stop_requested()) {
              if (std::chrono::steady_clock::now() >= deadline) {
                timeout_fired.store(true);
                internal.request_stop();
                return;
              }
              std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
          });
    } catch (const std::bad_alloc&) {
      internal.request_stop();
      report.state = ExecutionState::failed;
      report.termination_reason = "timeout_thread_failure";
      report.reasons.push_back(
          "host could not allocate the graph timeout thread");
      report.finished_at = utc_now_iso8601();
      return report;
    } catch (const std::system_error&) {
      internal.request_stop();
      report.state = ExecutionState::failed;
      report.termination_reason = "timeout_thread_failure";
      report.reasons.push_back(
          "host could not create the graph timeout thread");
      report.finished_at = utc_now_iso8601();
      return report;
    }
  }

  const auto allocate_in =
      [&context](std::string_view space,
                 std::uint64_t bytes) -> Result<HostAllocation> {
    if (space.empty() || space == context.memory_space) {
      return context.allocate(bytes);
    }
    if (!context.allocate_space) {
      return Status(StatusCode::unsupported,
                    "memory space '" + std::string(space) +
                        "' has no allocator in this execution context");
    }
    return context.allocate_space(space, bytes);
  };

  std::map<std::string, Tensor, std::less<>> values;
  std::map<std::string, std::string, std::less<>> value_spaces;
  for (const auto& input : graph.inputs) {
    auto tensor = input.values.empty()
                      ? Tensor::zeros(input.shape, input.dtype,
                                      context.allocate)
                      : Tensor::from_values(input.shape, input.dtype,
                                            input.values, context.allocate);
    if (!tensor.ok()) {
      report.state = ExecutionState::failed;
      report.termination_reason = "input_allocation_failed";
      report.reasons.push_back("input '" + input.id + "': " +
                               tensor.status().to_string());
      report.finished_at = utc_now_iso8601();
      return report;
    }
    values.emplace(input.id, std::move(tensor.value()));
    value_spaces.emplace(input.id, context.memory_space);
  }

  std::map<std::string, std::uint64_t, std::less<>> consumers;
  for (const auto& node : graph.nodes) {
    for (const auto& input : node.inputs) {
      ++consumers[input];
    }
  }
  const auto is_output = [&graph](std::string_view id) {
    return std::find(graph.outputs.begin(), graph.outputs.end(), id) !=
           graph.outputs.end();
  };

  const auto wall_start = std::chrono::steady_clock::now();
  const std::clock_t cpu_start = std::clock();

  std::vector<std::size_t> dependencies(graph.nodes.size(), 0);
  std::vector<std::vector<std::size_t>> dependents(graph.nodes.size());
  std::map<std::string, std::size_t, std::less<>> node_indices;
  for (std::size_t index = 0; index < graph.nodes.size(); ++index) {
    node_indices.emplace(graph.nodes[index].id, index);
  }
  for (std::size_t index = 0; index < graph.nodes.size(); ++index) {
    for (const auto& input : graph.nodes[index].inputs) {
      const auto dependency = node_indices.find(input);
      if (dependency == node_indices.end()) {
        continue;
      }
      ++dependencies[index];
      dependents[dependency->second].push_back(index);
    }
  }
  std::deque<std::size_t> ready;
  for (std::size_t index = 0; index < dependencies.size(); ++index) {
    if (dependencies[index] == 0) {
      ready.push_back(index);
    }
  }

  std::mutex state_mutex;
  std::condition_variable state_changed;
  std::vector<std::optional<NodeExecutionReport>> node_reports(
      graph.nodes.size());
  std::vector<std::vector<GraphTransferReport>> node_transfers(
      graph.nodes.size());
  std::vector<std::thread> workers;
  std::size_t active = 0;
  std::size_t completed = 0;
  std::size_t allocated_threads = 0;
  bool failed = false;
  unsigned max_active_nodes = 0;
  const std::size_t thread_budget = std::max<std::size_t>(1, context.threads);

  const auto execute_node = [&](std::size_t index, unsigned worker_threads) {
    const auto& node = graph.nodes[index];
    std::vector<Tensor> inputs;
    std::vector<std::string> source_spaces;
    std::string failure;
    {
      std::lock_guard lock(state_mutex);
      inputs.reserve(node.inputs.size());
      source_spaces.reserve(node.inputs.size());
      for (const auto& input_id : node.inputs) {
        const auto value = values.find(input_id);
        if (value == values.end()) {
          failure = "references missing '" + input_id + "'";
          break;
        }
        inputs.push_back(value->second);
        const auto space = value_spaces.find(input_id);
        source_spaces.push_back(space == value_spaces.end()
                                    ? context.memory_space
                                    : space->second);
      }
    }

    const auto fail = [&](std::string reason,
                          std::optional<NodeExecutionReport> node_report,
                          std::vector<GraphTransferReport> transfers) {
      std::lock_guard lock(state_mutex);
      if (node_report.has_value()) {
        node_reports[index] = std::move(node_report);
      }
      node_transfers[index] = std::move(transfers);
      report.reasons.push_back("node '" + node.id + "': " + std::move(reason));
      failed = true;
      --active;
      allocated_threads -= worker_threads;
      ++completed;
      state_changed.notify_all();
    };

    if (!failure.empty()) {
      fail(std::move(failure), std::nullopt, {});
      return;
    }
    const DType dtype = inputs.front().dtype();

    NodePlacement placement;
    if (context.select_placement) {
      auto selected = context.select_placement(node, dtype);
      if (!selected.ok()) {
        fail(selected.status().to_string(), std::nullopt, {});
        return;
      }
      placement = std::move(selected.value());
      if (placement.memory_space.empty()) {
        placement.memory_space = context.memory_space;
      }
    } else {
      if (!node.unit.empty() || !node.memory_space.empty()) {
        fail("declares an explicit placement, but the execution context has no "
             "placement selector",
             std::nullopt, {});
        return;
      }
      auto route = context.select_unit(node.operation, dtype);
      if (!route.ok()) {
        fail(route.status().to_string(), std::nullopt, {});
        return;
      }
      placement = NodePlacement{route.value().unit_id, route.value().backend,
                                context.memory_space};
    }
    if (!node.unit.empty() && placement.unit_id != node.unit) {
      fail("requested unit '" + node.unit + "', but the runtime selected '" +
               placement.unit_id + "'",
           std::nullopt, {});
      return;
    }
    if (!node.memory_space.empty() &&
        placement.memory_space != node.memory_space) {
      fail("requested memory space '" + node.memory_space +
               "', but the runtime selected '" + placement.memory_space + "'",
           std::nullopt, {});
      return;
    }

    std::uint64_t input_transfer_bytes = 0;
    std::uint64_t input_transfer_ns = 0;
    std::uint64_t input_transfer_us = 0;
    std::vector<Tensor> node_inputs;
    std::vector<GraphTransferReport> transfers;
    node_inputs.reserve(inputs.size());
    for (std::size_t input_index = 0; input_index < inputs.size();
         ++input_index) {
      const auto& input_id = node.inputs[input_index];
      const std::string& source_space = source_spaces[input_index];
      if (source_space == placement.memory_space) {
        node_inputs.push_back(inputs[input_index]);
        continue;
      }
      if (!context.transfer) {
        fail("input '" + input_id + "' requires a " + source_space + " -> " +
                 placement.memory_space +
                 " transfer, but the execution context has no transfer "
                 "function",
             std::nullopt, std::move(transfers));
        return;
      }
      auto copied = Tensor::create(
          inputs[input_index].shape(), inputs[input_index].dtype(),
          [&allocate_in, &placement](std::uint64_t bytes) {
            return allocate_in(placement.memory_space, bytes);
          });
      if (!copied.ok()) {
        fail("input '" + input_id + "': " + copied.status().to_string(),
             std::nullopt, std::move(transfers));
        return;
      }
      auto transfer = context.transfer(
          source_space, placement.memory_space, inputs[input_index].data(),
          copied.value().data(), inputs[input_index].bytes());
      if (!transfer.ok()) {
        fail("input '" + input_id + "': " + transfer.status().to_string(),
             std::nullopt, std::move(transfers));
        return;
      }
      GraphTransferReport transfer_report = transfer.value();
      transfer_report.from = source_space;
      transfer_report.to = placement.memory_space;
      transfer_report.bytes = inputs[input_index].bytes();
      input_transfer_bytes += transfer_report.bytes;
      input_transfer_ns += transfer_report.duration_ns;
      input_transfer_us += transfer_report.duration_us;
      transfers.push_back(transfer_report);
      node_inputs.push_back(std::move(copied.value()));
    }

    const auto node_start = std::chrono::steady_clock::now();
    BufferAllocator output_allocator =
        [&allocate_in, &placement](std::uint64_t bytes) {
          return allocate_in(placement.memory_space, bytes);
        };
    auto result = execute_operation(node.operation, node_inputs, node.params,
                                    worker_threads, internal.get_token(),
                                    output_allocator);
    const auto node_finish = std::chrono::steady_clock::now();
    NodeExecutionReport node_report;
    node_report.id = node.id;
    node_report.operation = node.operation;
    node_report.unit = placement.unit_id;
    node_report.backend = placement.backend;
    node_report.dtype = dtype_name(dtype);
    node_report.memory_space = placement.memory_space;
    node_report.worker_threads = worker_threads;
    node_report.input_transfer_bytes = input_transfer_bytes;
    node_report.input_transfer_ns = input_transfer_ns;
    node_report.input_transfer_us = input_transfer_us;
    node_report.wall_time_us = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(node_finish -
                                                              node_start)
            .count());
    if (!result.ok()) {
      node_report.succeeded = false;
      node_report.detail = result.status().to_string();
      fail(result.status().to_string(), std::move(node_report),
           std::move(transfers));
      return;
    }
    node_report.succeeded = true;
    node_report.detail = result.value().detail;
    node_report.shape = result.value().output.shape();
    node_report.checksum = result.value().output.checksum();

    {
      std::lock_guard lock(state_mutex);
      node_reports[index] = std::move(node_report);
      node_transfers[index] = std::move(transfers);
      values[node.id] = std::move(result.value().output);
      value_spaces[node.id] = placement.memory_space;
      for (const auto& input_id : node.inputs) {
        const auto remaining = consumers.find(input_id);
        if (remaining == consumers.end()) {
          continue;
        }
        if (remaining->second > 0) {
          --remaining->second;
        }
        if (remaining->second == 0 && !is_output(input_id)) {
          values.erase(input_id);
          value_spaces.erase(input_id);
        }
      }
      for (const std::size_t dependent : dependents[index]) {
        if (dependencies[dependent] > 0) {
          --dependencies[dependent];
        }
        if (dependencies[dependent] == 0) {
          ready.push_back(dependent);
        }
      }
      --active;
      allocated_threads -= worker_threads;
      ++completed;
      state_changed.notify_all();
    }
  };

  try {
    workers.reserve(graph.nodes.size());
  } catch (const std::bad_alloc&) {
    report.state = ExecutionState::failed;
    report.termination_reason = "scheduler_thread_failure";
    report.reasons.push_back(
        "host could not allocate workload scheduler bookkeeping");
    report.finished_at = utc_now_iso8601();
    return report;
  }

  while (true) {
    std::size_t index = 0;
    unsigned worker_threads = 1;
    {
      std::unique_lock lock(state_mutex);
      state_changed.wait(lock, [&] {
        return failed || internal.stop_requested() ||
               completed == graph.nodes.size() ||
               (!ready.empty() && allocated_threads < thread_budget) ||
               active == 0;
      });
      if (failed || internal.stop_requested()) {
        if (active == 0) {
          break;
        }
        state_changed.wait(lock, [&] { return active == 0; });
        break;
      }
      if (completed == graph.nodes.size()) {
        break;
      }
      if (ready.empty()) {
        if (active == 0) {
          report.reasons.push_back(
              "workload scheduler reached an empty ready queue");
          failed = true;
          break;
        }
        continue;
      }
      if (allocated_threads >= thread_budget) {
        continue;
      }
      index = ready.front();
      ready.pop_front();
      const std::size_t available = thread_budget - allocated_threads;
      const std::size_t ready_count = ready.size() + 1;
      worker_threads = static_cast<unsigned>(
          std::max<std::size_t>(1, available / ready_count));
      allocated_threads += worker_threads;
      ++active;
      max_active_nodes =
          std::max(max_active_nodes, static_cast<unsigned>(active));
    }
    try {
      workers.emplace_back(execute_node, index, worker_threads);
    } catch (const std::bad_alloc&) {
      std::lock_guard lock(state_mutex);
      report.reasons.push_back(
          "host could not allocate workload scheduler bookkeeping");
      failed = true;
      --active;
      allocated_threads -= worker_threads;
      ++completed;
      state_changed.notify_all();
      break;
    } catch (const std::system_error&) {
      std::lock_guard lock(state_mutex);
      report.reasons.push_back(
          "host could not create a workload worker thread");
      failed = true;
      --active;
      allocated_threads -= worker_threads;
      ++completed;
      state_changed.notify_all();
      break;
    }
  }
  for (auto& worker : workers) {
    if (worker.joinable()) {
      worker.join();
    }
  }
  report.scheduler = max_active_nodes > 1 ? "dependency-ready" : "sequential";
  report.max_active_nodes = max_active_nodes;
  for (const std::size_t index : order.value()) {
    if (!node_reports[index].has_value()) {
      continue;
    }
    report.nodes.push_back(std::move(*node_reports[index]));
    for (auto& transfer : node_transfers[index]) {
      report.transfers.push_back(std::move(transfer));
    }
  }

  if (timer.joinable()) {
    timer.request_stop();
    timer.join();
  }
  const auto wall_finish = std::chrono::steady_clock::now();
  const std::clock_t cpu_finish = std::clock();
  report.wall_time_us = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(wall_finish -
                                                            wall_start)
          .count());
  report.cpu_time_us = cpu_time_us(cpu_start, cpu_finish);
  if (context.memory_stats) {
    const MemoryStats stats = context.memory_stats();
    report.memory_current_bytes = stats.current_bytes;
    report.memory_peak_bytes = stats.peak_bytes;
  }
  report.finished_at = utc_now_iso8601();

  if (internal.stop_requested()) {
    report.succeeded = false;
    report.state = timeout_fired.load() ? ExecutionState::timed_out
                                        : ExecutionState::cancelled;
    report.termination_reason = timeout_fired.load() ? "timeout" : "cancellation";
    report.reasons.push_back(
        timeout_fired.load()
            ? "Graph execution stopped cooperatively after the configured "
              "timeout."
            : "Graph execution stopped cooperatively after a cancellation "
              "request.");
    return report;
  }
  if (failed) {
    report.succeeded = false;
    report.state = ExecutionState::failed;
    report.termination_reason = "node_failure";
    return report;
  }
  for (const auto& output_id : graph.outputs) {
    const auto value = values.find(output_id);
    if (value == values.end()) {
      report.succeeded = false;
      report.state = ExecutionState::failed;
      report.termination_reason = "missing_output";
      report.reasons.push_back("graph output '" + output_id +
                               "' was not produced");
      return report;
    }
    auto output_report = tensor_report(output_id, value->second);
    const auto space = value_spaces.find(output_id);
    if (space != value_spaces.end()) {
      output_report.memory_space = space->second;
    }
    report.outputs.push_back(std::move(output_report));
  }
  report.succeeded = true;
  report.state = ExecutionState::completed;
  report.termination_reason = "completed";
  report.reasons.push_back("All graph nodes executed successfully.");
  return report;
}

namespace {

void write_strings(std::ostringstream& out,
                   const std::vector<std::string>& values,
                   std::string_view indent) {
  out << "[\n";
  for (std::size_t index = 0; index < values.size(); ++index) {
    out << indent << "  " << json::quote(values[index])
        << (index + 1 == values.size() ? "\n" : ",\n");
  }
  out << indent << "]";
}

void write_tensor(std::ostringstream& out, const TensorReport& tensor,
                  std::string_view indent) {
  out << indent << "{\n";
  out << indent << "  \"id\": " << json::quote(tensor.id) << ",\n";
  out << indent << "  \"dtype\": " << json::quote(tensor.dtype) << ",\n";
  out << indent << "  \"shape\": ";
  write_shape(out, tensor.shape);
  out << ",\n";
  out << indent << "  \"memory_space\": "
      << json::quote(tensor.memory_space) << ",\n";
  out << indent << "  \"bytes\": " << tensor.bytes << ",\n";
  out << indent << "  \"checksum\": " << tensor.checksum << ",\n";
  out << indent << "  \"values\": [";
  for (std::size_t index = 0; index < tensor.values.size(); ++index) {
    if (index != 0) {
      out << ",";
    }
    write_number(out, tensor.values[index]);
  }
  out << "],\n";
  out << indent << "  \"values_truncated\": "
      << (tensor.values_truncated ? "true" : "false") << "\n";
  out << indent << "}";
}

void write_node(std::ostringstream& out, const NodeExecutionReport& node,
                std::string_view indent) {
  out << indent << "{\n";
  out << indent << "  \"id\": " << json::quote(node.id) << ",\n";
  out << indent << "  \"operation\": " << json::quote(node.operation)
      << ",\n";
  out << indent << "  \"unit\": " << json::quote(node.unit) << ",\n";
  out << indent << "  \"backend\": " << json::quote(node.backend) << ",\n";
  out << indent << "  \"dtype\": " << json::quote(node.dtype) << ",\n";
  out << indent << "  \"memory_space\": "
      << json::quote(node.memory_space) << ",\n";
  out << indent << "  \"shape\": ";
  write_shape(out, node.shape);
  out << ",\n";
  out << indent << "  \"worker_threads\": " << node.worker_threads << ",\n";
  out << indent << "  \"succeeded\": " << (node.succeeded ? "true" : "false")
      << ",\n";
  out << indent << "  \"wall_time_us\": " << node.wall_time_us << ",\n";
  out << indent << "  \"input_transfer_bytes\": "
      << node.input_transfer_bytes << ",\n";
  out << indent << "  \"input_transfer_ns\": " << node.input_transfer_ns
      << ",\n";
  out << indent << "  \"input_transfer_us\": " << node.input_transfer_us
      << ",\n";
  out << indent << "  \"checksum\": " << node.checksum << ",\n";
  out << indent << "  \"detail\": " << json::quote(node.detail) << "\n";
  out << indent << "}";
}

void write_transfer(std::ostringstream& out,
                    const GraphTransferReport& transfer,
                    std::string_view indent) {
  out << indent << "{\n";
  out << indent << "  \"from\": " << json::quote(transfer.from) << ",\n";
  out << indent << "  \"to\": " << json::quote(transfer.to) << ",\n";
  out << indent << "  \"link_id\": " << json::quote(transfer.link_id)
      << ",\n";
  out << indent << "  \"bytes\": " << transfer.bytes << ",\n";
  out << indent << "  \"duration_ns\": " << transfer.duration_ns << ",\n";
  out << indent << "  \"duration_us\": " << transfer.duration_us << ",\n";
  out << indent << "  \"verified\": "
      << (transfer.verified ? "true" : "false") << "\n";
  out << indent << "}";
}

}  // namespace

std::string to_json(const GraphExecutionReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"workload\": " << json::quote(report.workload) << ",\n";
  out << "  \"device_id\": " << json::quote(report.device_id) << ",\n";
  out << "  \"device_kind\": " << json::quote(report.device_kind) << ",\n";
  out << "  \"backend\": " << json::quote(report.backend) << ",\n";
  out << "  \"provenance\": " << json::quote(report.provenance) << ",\n";
  out << "  \"execution_class\": " << json::quote(report.execution_class)
      << ",\n";
  out << "  \"queue_id\": " << json::quote(report.queue_id) << ",\n";
  out << "  \"memory_space\": " << json::quote(report.memory_space) << ",\n";
  out << "  \"software_emulation\": "
      << (report.software_emulation ? "true" : "false") << ",\n";
  out << "  \"succeeded\": " << (report.succeeded ? "true" : "false")
      << ",\n";
  out << "  \"state\": " << json::quote(execution_state_name(report.state))
      << ",\n";
  out << "  \"termination_reason\": "
      << json::quote(report.termination_reason) << ",\n";
  out << "  \"started_at\": " << json::quote(report.started_at) << ",\n";
  out << "  \"finished_at\": " << json::quote(report.finished_at) << ",\n";
  out << "  \"scheduler\": " << json::quote(report.scheduler) << ",\n";
  out << "  \"threads\": " << report.threads << ",\n";
  out << "  \"max_active_nodes\": " << report.max_active_nodes << ",\n";
  out << "  \"timeout_ms\": " << report.timeout_ms << ",\n";
  out << "  \"wall_time_us\": " << report.wall_time_us << ",\n";
  out << "  \"cpu_time_us\": " << report.cpu_time_us << ",\n";
  out << "  \"node_count\": " << report.node_count << ",\n";
  out << "  \"memory\": {\n";
  out << "    \"current_bytes\": " << report.memory_current_bytes << ",\n";
  out << "    \"peak_bytes\": " << report.memory_peak_bytes << "\n";
  out << "  },\n";
  out << "  \"outputs\": [\n";
  for (std::size_t index = 0; index < report.outputs.size(); ++index) {
    write_tensor(out, report.outputs[index], "    ");
    out << (index + 1 == report.outputs.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"nodes\": [\n";
  for (std::size_t index = 0; index < report.nodes.size(); ++index) {
    write_node(out, report.nodes[index], "    ");
    out << (index + 1 == report.nodes.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"transfers\": [\n";
  for (std::size_t index = 0; index < report.transfers.size(); ++index) {
    write_transfer(out, report.transfers[index], "    ");
    out << (index + 1 == report.transfers.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"reasons\": ";
  write_strings(out, report.reasons, "  ");
  out << ",\n";
  out << "  \"warnings\": ";
  write_strings(out, report.warnings, "  ");
  out << "\n}\n";
  return out.str();
}

}  // namespace avant::compute
