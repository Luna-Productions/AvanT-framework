// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <functional>
#include "avant/core/stop.hpp"
#include <string>
#include <string_view>
#include <vector>

#include "avant/compute/operations.hpp"
#include "avant/core/result.hpp"
#include "avant/memory/host_memory.hpp"
#include "avant/runtime/execution.hpp"

namespace avant::compute {

struct GraphInput {
  std::string id;
  std::vector<std::uint64_t> shape;
  DType dtype = DType::f64;
  std::vector<double> values;
};

struct GraphNode {
  std::string id;
  std::string operation;
  std::vector<std::string> inputs;
  OperationParams params;
  // Optional placement affinity. Empty means "let the device choose".
  std::string unit;
  std::string memory_space;
};

struct ComputeGraph {
  std::string schema;
  std::string id;
  std::vector<GraphInput> inputs;
  std::vector<GraphNode> nodes;
  std::vector<std::string> outputs;
};

// Parses avant.workload/v1. Nodes may be declared in any order; dependency
// planning and cycle detection happen during execution.
[[nodiscard]] Result<ComputeGraph> parse_compute_graph(std::string_view text);
[[nodiscard]] std::string to_json(const ComputeGraph& graph);

// Upper bound for benchmark matrices. It keeps deterministic benchmark
// generation and graph execution within a predictable memory envelope.
inline constexpr unsigned kMaxBenchmarkMatrixSize = 2048;

// Creates a deterministic benchmark graph for one operation. This is used by
// `hardware execute --operation` and the evolution engine; it is not a model
// runtime.
[[nodiscard]] Result<ComputeGraph> make_benchmark_graph(
    std::string_view operation, std::string_view dtype, unsigned size);

struct UnitRoute {
  std::string unit_id;
  std::string backend;
};

struct NodePlacement {
  std::string unit_id;
  std::string backend;
  std::string memory_space;
};

struct GraphTransferReport {
  std::string from;
  std::string to;
  std::string link_id;
  std::uint64_t bytes = 0;
  std::uint64_t duration_ns = 0;
  std::uint64_t duration_us = 0;
  bool verified = false;
};

using UnitSelector = std::function<Result<UnitRoute>(
    std::string_view operation, DType dtype)>;
using NodePlacementSelector = std::function<Result<NodePlacement>(
    const GraphNode& node, DType dtype)>;
using SpaceAllocator = std::function<Result<HostAllocation>(
    std::string_view space_id, std::uint64_t bytes)>;
using TransferFunction = std::function<Result<GraphTransferReport>(
    std::string_view from, std::string_view to, const void* source,
    void* destination, std::uint64_t bytes)>;
using MemoryStatsProvider = std::function<MemoryStats()>;

struct GraphExecutionContext {
  std::string device_id;
  std::string device_kind;
  std::string backend;
  std::string provenance;
  std::string execution_class;
  std::string queue_id;
  std::string memory_space;
  bool software_emulation = false;
  unsigned threads = 1;
  std::uint64_t timeout_ms = 0;
  BufferAllocator allocate;
  // Optional multi-space path. When set, allocation and cross-space copies
  // are routed through the compiled memory architecture.
  SpaceAllocator allocate_space;
  TransferFunction transfer;
  UnitSelector select_unit;
  NodePlacementSelector select_placement;
  MemoryStatsProvider memory_stats;
};

struct TensorReport {
  std::string id;
  std::string dtype;
  std::vector<std::uint64_t> shape;
  std::string memory_space;
  std::uint64_t bytes = 0;
  std::uint64_t checksum = 0;
  std::vector<double> values;
  bool values_truncated = false;
};

struct NodeExecutionReport {
  std::string id;
  std::string operation;
  std::string unit;
  std::string backend;
  std::string dtype;
  std::string memory_space;
  std::vector<std::uint64_t> shape;
  unsigned worker_threads = 1;
  bool succeeded = false;
  std::uint64_t wall_time_us = 0;
  std::uint64_t input_transfer_bytes = 0;
  std::uint64_t input_transfer_ns = 0;
  std::uint64_t input_transfer_us = 0;
  std::uint64_t checksum = 0;
  std::string detail;
};

struct GraphExecutionReport {
  std::string schema;
  std::string workload;
  std::string device_id;
  std::string device_kind;
  std::string backend;
  std::string provenance;
  std::string execution_class;
  std::string queue_id;
  std::string memory_space;
  bool software_emulation = false;
  bool succeeded = false;
  ExecutionState state = ExecutionState::rejected;
  std::string termination_reason;
  std::string started_at;
  std::string finished_at;
  std::string scheduler = "sequential";
  unsigned threads = 0;
  unsigned max_active_nodes = 0;
  std::uint64_t timeout_ms = 0;
  std::uint64_t wall_time_us = 0;
  std::uint64_t cpu_time_us = 0;
  std::uint64_t node_count = 0;
  std::uint64_t memory_current_bytes = 0;
  std::uint64_t memory_peak_bytes = 0;
  std::vector<TensorReport> outputs;
  std::vector<NodeExecutionReport> nodes;
  std::vector<GraphTransferReport> transfers;
  std::vector<std::string> reasons;
  std::vector<std::string> warnings;
};

[[nodiscard]] Result<GraphExecutionReport> execute_graph(
    const ComputeGraph& graph, const GraphExecutionContext& context,
    avant::StopToken token = {});

[[nodiscard]] std::string to_json(const GraphExecutionReport& report);

}  // namespace avant::compute
