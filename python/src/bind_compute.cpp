// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "bindings.hpp"
#include "helpers.hpp"

namespace avant::python {
namespace {

class MemoryEngine {
 public:
  explicit MemoryEngine(std::uint64_t limit_bytes)
      : engine_(take(HostMemoryEngine::create(limit_bytes))) {}

  static std::unique_ptr<MemoryEngine> from_fabric(
      const FabricReport& fabric, const std::string& pool_id) {
    const MemoryPool* selected = nullptr;
    for (const auto& pool : fabric.memory_pools) {
      if (!pool_id.empty()) {
        if (pool.id == pool_id) {
          selected = &pool;
          break;
        }
      } else if (pool.available && pool.domain == "host_ram") {
        selected = &pool;
        break;
      }
    }
    if (selected == nullptr) {
      if (!pool_id.empty()) {
        throw NotFoundError("unknown fabric memory pool '" + pool_id + "'");
      }
      throw NotFoundError("no available host_ram memory pool was discovered");
    }
    if (!selected->available) {
      throw UnavailableError("memory pool '" + selected->id +
                             "' is not available");
    }
    std::uint64_t limit = selected->available_bytes;
    if (limit == 0) {
      limit = selected->effective_total_bytes;
    }
    if (limit == 0) {
      limit = selected->total_bytes;
    }
    if (limit == 0) {
      throw ResourceExhaustedError("memory pool '" + selected->id +
                                   "' reports zero usable bytes");
    }
    return std::make_unique<MemoryEngine>(limit);
  }

  HostMemoryEngine& engine() noexcept { return engine_; }
  const HostMemoryEngine& engine() const noexcept { return engine_; }

 private:
  HostMemoryEngine engine_;
};

compute::BufferAllocator allocator_for(MemoryEngine& memory) {
  return [&memory](std::uint64_t bytes) {
    return memory.engine().allocate(bytes);
  };
}

}  // namespace

void bind_compute(py::module_& module) {
  py::class_<MemoryStats>(module, "MemoryStats",
                          "Current and peak host-memory accounting.")
      .def_readonly("limit_bytes", &MemoryStats::limit_bytes)
      .def_readonly("current_bytes", &MemoryStats::current_bytes)
      .def_readonly("peak_bytes", &MemoryStats::peak_bytes)
      .def_readonly("allocation_count", &MemoryStats::allocation_count)
      .def("__repr__", [](const MemoryStats& stats) {
        return "MemoryStats(limit_bytes=" +
               std::to_string(stats.limit_bytes) +
               ", current_bytes=" + std::to_string(stats.current_bytes) +
               ", peak_bytes=" + std::to_string(stats.peak_bytes) + ")";
      });

  py::class_<MemoryEngine>(module, "MemoryEngine",
                           "Explicit host-memory capacity for tensor "
                           "allocation. It never invents capacity.")
      .def(py::init([](std::uint64_t limit_bytes) {
             return std::make_unique<MemoryEngine>(limit_bytes);
           }),
           py::arg("limit_bytes"))
      .def_static("from_fabric", &MemoryEngine::from_fabric,
                  py::arg("fabric"), py::arg("pool_id") = "",
                  "Create an engine bounded by an available host_ram pool.")
      .def_property_readonly("limit_bytes", [](const MemoryEngine& memory) {
        return memory.engine().limit_bytes();
      })
      .def("stats", [](const MemoryEngine& memory) {
        return memory.engine().stats();
      })
      .def("__repr__", [](const MemoryEngine& memory) {
        return "MemoryEngine(limit_bytes=" +
               std::to_string(memory.engine().limit_bytes()) + ")";
      });

  py::class_<compute::Tensor>(module, "Tensor",
                              "A typed, host-backed multidimensional tensor.")
      .def_static(
          "create",
          [](const std::vector<std::uint64_t>& shape,
             const std::string& dtype, MemoryEngine& memory) {
            return take(compute::Tensor::create(
                shape, dtype_from_string(dtype), allocator_for(memory)));
          },
          py::arg("shape"), py::arg("dtype"), py::arg("memory"),
          "Allocate a zero-initialized tensor through an explicit memory "
          "engine.")
      .def_static(
          "zeros",
          [](const std::vector<std::uint64_t>& shape,
             const std::string& dtype, MemoryEngine& memory) {
            return take(compute::Tensor::zeros(
                shape, dtype_from_string(dtype), allocator_for(memory)));
          },
          py::arg("shape"), py::arg("dtype"), py::arg("memory"))
      .def_static(
          "from_values",
          [](const std::vector<std::uint64_t>& shape,
             const std::string& dtype, const std::vector<double>& values,
             MemoryEngine& memory) {
            return take(compute::Tensor::from_values(
                shape, dtype_from_string(dtype), values,
                allocator_for(memory)));
          },
          py::arg("shape"), py::arg("dtype"), py::arg("values"),
          py::arg("memory"))
      .def_property_readonly("dtype", [](const compute::Tensor& tensor) {
        return std::string(compute::dtype_name(tensor.dtype()));
      })
      .def_property_readonly("shape", [](const compute::Tensor& tensor) {
        return tensor.shape();
      })
      .def_property_readonly("element_count",
                             &compute::Tensor::element_count)
      .def_property_readonly("bytes", &compute::Tensor::bytes)
      .def_property_readonly("valid", &compute::Tensor::valid)
      .def_property_readonly("checksum", &compute::Tensor::checksum)
      .def("values", &compute::Tensor::values,
           "Return all values as Python floats.")
      .def("get", &compute::Tensor::get, py::arg("index"))
      .def("set", &compute::Tensor::set, py::arg("index"), py::arg("value"))
      .def("__len__", &compute::Tensor::element_count)
      .def("__getitem__",
           [](const compute::Tensor& tensor, py::ssize_t index) {
             if (index < 0) {
               index += static_cast<py::ssize_t>(tensor.element_count());
             }
             if (index < 0 ||
                 static_cast<std::uint64_t>(index) >= tensor.element_count()) {
               throw py::index_error("tensor index out of range");
             }
             return tensor.get(static_cast<std::uint64_t>(index));
           })
      .def("__setitem__",
           [](compute::Tensor& tensor, py::ssize_t index, double value) {
             if (index < 0) {
               index += static_cast<py::ssize_t>(tensor.element_count());
             }
             if (index < 0 ||
                 static_cast<std::uint64_t>(index) >= tensor.element_count()) {
               throw py::index_error("tensor index out of range");
             }
             tensor.set(static_cast<std::uint64_t>(index), value);
           })
      .def("__repr__", [](const compute::Tensor& tensor) {
        return "Tensor(dtype='" +
               std::string(compute::dtype_name(tensor.dtype())) +
               "', shape=" + compute::shape_to_string(tensor.shape()) +
               ", bytes=" + std::to_string(tensor.bytes()) + ")";
      });

  py::class_<compute::OperationParams>(module, "OperationParams",
                                       "Optional operation parameters.")
      .def(py::init([](std::int64_t axis, double epsilon, double scale,
                       bool causal, std::vector<std::uint64_t> shape) {
             compute::OperationParams params;
             params.axis = axis;
             params.epsilon = epsilon;
             params.scale = scale;
             params.causal = causal;
             params.shape = std::move(shape);
             return params;
           }),
           py::arg("axis") = -1, py::arg("epsilon") = 1e-5,
           py::arg("scale") = 0.0, py::arg("causal") = false,
           py::arg("shape") = std::vector<std::uint64_t>{})
      .def_readwrite("axis", &compute::OperationParams::axis)
      .def_readwrite("epsilon", &compute::OperationParams::epsilon)
      .def_readwrite("scale", &compute::OperationParams::scale)
      .def_readwrite("causal", &compute::OperationParams::causal)
      .def_readwrite("shape", &compute::OperationParams::shape);

  py::class_<compute::OperationInfo>(module, "OperationInfo",
                                     "One operation in the CPU catalog.")
      .def_readonly("id", &compute::OperationInfo::id)
      .def_readonly("category", &compute::OperationInfo::category)
      .def_readonly("backend", &compute::OperationInfo::backend)
      .def_readonly("dtypes", &compute::OperationInfo::dtypes)
      .def_readonly("input_types", &compute::OperationInfo::input_types)
      .def_readonly("output_types", &compute::OperationInfo::output_types)
      .def_readonly("semantics", &compute::OperationInfo::semantics)
      .def_readonly("parameters", &compute::OperationInfo::parameters)
      .def_readonly("min_inputs", &compute::OperationInfo::min_inputs)
      .def_readonly("max_inputs", &compute::OperationInfo::max_inputs);

  py::class_<compute::ComponentInfo>(module, "ComponentInfo",
                                     "One logical processing-unit kind.")
      .def_readonly("id", &compute::ComponentInfo::id)
      .def_readonly("execution", &compute::ComponentInfo::execution)
      .def_readonly("operations", &compute::ComponentInfo::operations)
      .def_readonly("dtypes", &compute::ComponentInfo::dtypes)
      .def_readonly("detail", &compute::ComponentInfo::detail);

  module.def(
      "operation_catalog",
      [] { return compute::operation_catalog(); },
      "Return the operations implemented by the CPU tensor runtime.");
  module.def("component_catalog", [] { return compute::component_catalog(); },
             "Return the logical processing-unit kinds.");

  py::class_<compute::OperationResult>(module, "OperationResult",
                                       "The result of one tensor operation.")
      .def_readonly("output", &compute::OperationResult::output)
      .def_readonly("detail", &compute::OperationResult::detail);

  module.def(
      "execute_operation",
      [](const std::string& operation,
         const std::vector<compute::Tensor>& inputs,
         MemoryEngine& memory, const compute::OperationParams& params,
         unsigned threads) {
        return take(compute::execute_operation(
            operation, inputs, params, threads, avant::StopToken{},
            allocator_for(memory)));
      },
      py::arg("operation"), py::arg("inputs"), py::arg("memory"),
      py::arg("params") = compute::OperationParams{},
      py::arg("threads") = 1,
      py::call_guard<py::gil_scoped_release>(),
      "Execute a real CPU kernel through the native operation dispatcher.");

  py::class_<compute::GraphInput>(module, "GraphInput",
                                  "A named workload input tensor.")
      .def(py::init([](std::string id, std::vector<std::uint64_t> shape,
                       std::string dtype, std::vector<double> values) {
             compute::GraphInput input;
             input.id = std::move(id);
             input.shape = std::move(shape);
             input.dtype = dtype_from_string(dtype);
             input.values = std::move(values);
             return input;
           }),
           py::arg("id"), py::arg("shape"), py::arg("dtype") = "f64",
           py::arg("values") = std::vector<double>{})
      .def_readwrite("id", &compute::GraphInput::id)
      .def_readwrite("shape", &compute::GraphInput::shape)
      .def_property(
          "dtype",
          [](const compute::GraphInput& input) {
            return std::string(compute::dtype_name(input.dtype));
          },
          [](compute::GraphInput& input, const std::string& dtype) {
            input.dtype = dtype_from_string(dtype);
          })
      .def_readwrite("values", &compute::GraphInput::values);

  py::class_<compute::GraphNode>(module, "GraphNode",
                                 "A workload graph node.")
      .def(py::init([](std::string id, std::string operation,
                       std::vector<std::string> inputs,
                       compute::OperationParams params, std::string unit,
                       std::string memory_space) {
             compute::GraphNode node;
             node.id = std::move(id);
             node.operation = std::move(operation);
             node.inputs = std::move(inputs);
             node.params = std::move(params);
             node.unit = std::move(unit);
             node.memory_space = std::move(memory_space);
             return node;
           }),
           py::arg("id"), py::arg("operation"), py::arg("inputs"),
           py::arg("params") = compute::OperationParams{},
           py::arg("unit") = "", py::arg("memory_space") = "")
      .def_readwrite("id", &compute::GraphNode::id)
      .def_readwrite("operation", &compute::GraphNode::operation)
      .def_readwrite("inputs", &compute::GraphNode::inputs)
      .def_readwrite("params", &compute::GraphNode::params)
      .def_readwrite("unit", &compute::GraphNode::unit)
      .def_readwrite("memory_space", &compute::GraphNode::memory_space);

  py::class_<compute::ComputeGraph>(module, "Workload",
                                    "A programmatic avant.workload/v1 graph.")
      .def(py::init([](std::string id) {
             if (id.empty()) {
               throw InvalidArgumentError("workload id must not be empty");
             }
             compute::ComputeGraph graph;
             graph.schema = std::string(kWorkloadSchema);
             graph.id = std::move(id);
             return graph;
           }),
           py::arg("id"))
      .def_static(
          "from_json",
          [](const std::string& text) {
            return take(compute::parse_compute_graph(text));
          },
          py::arg("text"), "Parse an avant.workload/v1 document.")
      .def_static(
          "load",
          [](const std::string& path) {
            return take(compute::parse_compute_graph(read_text_file(path)));
          },
          py::arg("path"), "Read and parse an avant.workload/v1 file.")
      .def_static(
          "from_benchmark",
          [](const std::string& operation, const std::string& dtype,
             unsigned size) {
            return take(compute::make_benchmark_graph(operation, dtype, size));
          },
          py::arg("operation") = "matmul", py::arg("dtype") = "uint64",
          py::arg("size") = 64,
          "Build the deterministic benchmark workload used by the benchmark harness.")
      .def_readonly("schema", &compute::ComputeGraph::schema)
      .def_readwrite("id", &compute::ComputeGraph::id)
      .def_readonly("inputs", &compute::ComputeGraph::inputs)
      .def_readonly("nodes", &compute::ComputeGraph::nodes)
      .def_readonly("outputs", &compute::ComputeGraph::outputs)
      .def("add_input",
           [](compute::ComputeGraph& self, const compute::GraphInput& input)
               -> compute::ComputeGraph& {
             if (input.id.empty()) {
               throw InvalidArgumentError("workload input id must not be empty");
             }
             self.inputs.push_back(input);
             return self;
           },
           py::arg("input"), py::return_value_policy::reference_internal)
      .def("add_input",
           [](compute::ComputeGraph& self, std::string id,
              std::vector<std::uint64_t> shape, std::string dtype,
              std::vector<double> values) -> compute::ComputeGraph& {
             if (id.empty()) {
               throw InvalidArgumentError("workload input id must not be empty");
             }
             compute::GraphInput input;
             input.id = std::move(id);
             input.shape = std::move(shape);
             input.dtype = dtype_from_string(dtype);
             input.values = std::move(values);
             self.inputs.push_back(std::move(input));
             return self;
           },
           py::arg("id"), py::arg("shape"), py::arg("dtype") = "f64",
           py::arg("values") = std::vector<double>{},
           py::return_value_policy::reference_internal)
      .def("add_node",
           [](compute::ComputeGraph& self, const compute::GraphNode& node)
               -> compute::ComputeGraph& {
             if (node.id.empty()) {
               throw InvalidArgumentError("workload node id must not be empty");
             }
             self.nodes.push_back(node);
             return self;
           },
           py::arg("node"), py::return_value_policy::reference_internal)
      .def("add_node",
           [](compute::ComputeGraph& self, std::string id,
              std::string operation, std::vector<std::string> inputs,
              compute::OperationParams params, std::string unit,
              std::string memory_space) -> compute::ComputeGraph& {
             if (id.empty()) {
               throw InvalidArgumentError("workload node id must not be empty");
             }
             compute::GraphNode node;
             node.id = std::move(id);
             node.operation = std::move(operation);
             node.inputs = std::move(inputs);
             node.params = std::move(params);
             node.unit = std::move(unit);
             node.memory_space = std::move(memory_space);
             self.nodes.push_back(std::move(node));
             return self;
           },
           py::arg("id"), py::arg("operation"), py::arg("inputs"),
           py::arg("params") = compute::OperationParams{},
           py::arg("unit") = "", py::arg("memory_space") = "",
           py::return_value_policy::reference_internal)
      .def("add_output",
           [](compute::ComputeGraph& self, const std::string& id)
               -> compute::ComputeGraph& {
             self.outputs.push_back(id);
             return self;
           },
           py::arg("id"), py::return_value_policy::reference_internal)
      .def("to_json", [](const compute::ComputeGraph& graph) {
        return compute::to_json(graph);
      })
      .def("__repr__", [](const compute::ComputeGraph& graph) {
        return "Workload(id='" + graph.id + "', inputs=" +
               std::to_string(graph.inputs.size()) + ", nodes=" +
               std::to_string(graph.nodes.size()) + ", outputs=" +
               std::to_string(graph.outputs.size()) + ")";
      });

  py::class_<compute::TensorReport>(module, "TensorReport",
                                    "One output tensor report.")
      .def_readonly("id", &compute::TensorReport::id)
      .def_readonly("dtype", &compute::TensorReport::dtype)
      .def_readonly("shape", &compute::TensorReport::shape)
      .def_readonly("memory_space", &compute::TensorReport::memory_space)
      .def_readonly("bytes", &compute::TensorReport::bytes)
      .def_readonly("checksum", &compute::TensorReport::checksum)
      .def_readonly("values", &compute::TensorReport::values)
      .def_readonly("values_truncated",
                    &compute::TensorReport::values_truncated);

  py::class_<compute::NodeExecutionReport>(module, "NodeExecutionReport",
                                           "One executed workload node.")
      .def_readonly("id", &compute::NodeExecutionReport::id)
      .def_readonly("operation", &compute::NodeExecutionReport::operation)
      .def_readonly("unit", &compute::NodeExecutionReport::unit)
      .def_readonly("backend", &compute::NodeExecutionReport::backend)
      .def_readonly("dtype", &compute::NodeExecutionReport::dtype)
      .def_readonly("memory_space",
                    &compute::NodeExecutionReport::memory_space)
      .def_readonly("shape", &compute::NodeExecutionReport::shape)
      .def_readonly("worker_threads",
                    &compute::NodeExecutionReport::worker_threads)
      .def_readonly("succeeded", &compute::NodeExecutionReport::succeeded)
      .def_readonly("wall_time_us",
                    &compute::NodeExecutionReport::wall_time_us)
      .def_readonly("input_transfer_bytes",
                    &compute::NodeExecutionReport::input_transfer_bytes)
      .def_readonly("input_transfer_ns",
                    &compute::NodeExecutionReport::input_transfer_ns)
      .def_readonly("input_transfer_us",
                    &compute::NodeExecutionReport::input_transfer_us)
      .def_readonly("checksum", &compute::NodeExecutionReport::checksum)
      .def_readonly("detail", &compute::NodeExecutionReport::detail);

  py::class_<compute::GraphTransferReport>(module, "GraphTransferReport",
                                           "One measured cross-space copy.")
      .def_readonly("source", &compute::GraphTransferReport::from)
      .def_readonly("target", &compute::GraphTransferReport::to)
      .def_readonly("link_id", &compute::GraphTransferReport::link_id)
      .def_readonly("bytes", &compute::GraphTransferReport::bytes)
      .def_readonly("duration_ns",
                    &compute::GraphTransferReport::duration_ns)
      .def_readonly("duration_us",
                    &compute::GraphTransferReport::duration_us)
      .def_readonly("verified", &compute::GraphTransferReport::verified);

  py::class_<compute::GraphExecutionReport>(module, "ExecutionReport",
                                            "A real workload execution report.")
      .def_readonly("schema", &compute::GraphExecutionReport::schema)
      .def_readonly("workload", &compute::GraphExecutionReport::workload)
      .def_readonly("device_id", &compute::GraphExecutionReport::device_id)
      .def_readonly("device_kind",
                    &compute::GraphExecutionReport::device_kind)
      .def_readonly("backend", &compute::GraphExecutionReport::backend)
      .def_readonly("provenance",
                    &compute::GraphExecutionReport::provenance)
      .def_readonly("execution_class",
                    &compute::GraphExecutionReport::execution_class)
      .def_readonly("queue_id", &compute::GraphExecutionReport::queue_id)
      .def_readonly("memory_space",
                    &compute::GraphExecutionReport::memory_space)
      .def_readonly("software_emulation",
                    &compute::GraphExecutionReport::software_emulation)
      .def_readonly("succeeded", &compute::GraphExecutionReport::succeeded)
      .def_property_readonly("state", [](const compute::GraphExecutionReport& report) {
        return std::string(execution_state_name(report.state));
      })
      .def_readonly("termination_reason",
                    &compute::GraphExecutionReport::termination_reason)
      .def_readonly("started_at", &compute::GraphExecutionReport::started_at)
      .def_readonly("finished_at",
                    &compute::GraphExecutionReport::finished_at)
      .def_readonly("scheduler", &compute::GraphExecutionReport::scheduler)
      .def_readonly("threads", &compute::GraphExecutionReport::threads)
      .def_readonly("max_active_nodes",
                    &compute::GraphExecutionReport::max_active_nodes)
      .def_readonly("timeout_ms",
                    &compute::GraphExecutionReport::timeout_ms)
      .def_readonly("wall_time_us",
                    &compute::GraphExecutionReport::wall_time_us)
      .def_readonly("cpu_time_us",
                    &compute::GraphExecutionReport::cpu_time_us)
      .def_readonly("node_count",
                    &compute::GraphExecutionReport::node_count)
      .def_readonly("memory_current_bytes",
                    &compute::GraphExecutionReport::memory_current_bytes)
      .def_readonly("memory_peak_bytes",
                    &compute::GraphExecutionReport::memory_peak_bytes)
      .def_readonly("outputs", &compute::GraphExecutionReport::outputs)
      .def_readonly("nodes", &compute::GraphExecutionReport::nodes)
      .def_readonly("transfers", &compute::GraphExecutionReport::transfers)
      .def_readonly("reasons", &compute::GraphExecutionReport::reasons)
      .def_readonly("warnings", &compute::GraphExecutionReport::warnings)
      .def("to_json", [](const compute::GraphExecutionReport& report) {
        return compute::to_json(report);
      })
      .def("__repr__", [](const compute::GraphExecutionReport& report) {
        return "ExecutionReport(workload='" + report.workload +
               "', state='" + execution_state_name(report.state) +
               "', succeeded=" + (report.succeeded ? "True" : "False") +
               ", nodes=" + std::to_string(report.node_count) + ")";
      });

  py::class_<ExecutionReport>(module, "BenchmarkReport",
                              "A legacy compiled-device benchmark report.")
      .def_readonly("schema", &ExecutionReport::schema)
      .def_readonly("workload", &ExecutionReport::workload)
      .def_readonly("device_id", &ExecutionReport::device_id)
      .def_readonly("backend", &ExecutionReport::backend)
      .def_readonly("device_kind", &ExecutionReport::device_kind)
      .def_readonly("execution_class", &ExecutionReport::execution_class)
      .def_readonly("queue_id", &ExecutionReport::queue_id)
      .def_readonly("processing_unit", &ExecutionReport::processing_unit)
      .def_readonly("memory_space", &ExecutionReport::memory_space)
      .def_readonly("software_emulation",
                    &ExecutionReport::software_emulation)
      .def_readonly("succeeded", &ExecutionReport::succeeded)
      .def_property_readonly("state", [](const ExecutionReport& report) {
        return std::string(execution_state_name(report.state));
      })
      .def_readonly("termination_reason",
                    &ExecutionReport::termination_reason)
      .def_readonly("requested_threads",
                    &ExecutionReport::requested_threads)
      .def_readonly("matrix_size", &ExecutionReport::matrix_size)
      .def_readonly("working_set_bytes",
                    &ExecutionReport::working_set_bytes)
      .def_readonly("checksum", &ExecutionReport::checksum)
      .def_readonly("wall_time_us", &ExecutionReport::wall_time_us)
      .def_readonly("cpu_time_us", &ExecutionReport::cpu_time_us)
      .def_readonly("timeout_ms", &ExecutionReport::timeout_ms)
      .def_readonly("cancelled", &ExecutionReport::cancelled)
      .def_readonly("timed_out", &ExecutionReport::timed_out)
      .def_readonly("memory_current_bytes",
                    &ExecutionReport::memory_current_bytes)
      .def_readonly("memory_peak_bytes",
                    &ExecutionReport::memory_peak_bytes)
      .def_readonly("reasons", &ExecutionReport::reasons)
      .def_readonly("warnings", &ExecutionReport::warnings)
      .def("to_json", [](const ExecutionReport& report) {
        return avant::to_json(report);
      })
      .def("__repr__", [](const ExecutionReport& report) {
        return "BenchmarkReport(workload='" + report.workload +
               "', state='" + execution_state_name(report.state) +
               "', succeeded=" + (report.succeeded ? "True" : "False") +
               ")";
      });
}

}  // namespace avant::python
