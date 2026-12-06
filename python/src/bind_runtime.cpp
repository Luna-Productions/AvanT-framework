// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cstdint>
#include <string>
#include <utility>

#include "bindings.hpp"
#include "helpers.hpp"

namespace avant::python {
namespace {

class Runtime {
 public:
  explicit Runtime(CompiledDevice device) : device_(std::move(device)) {
    if (!device_.executable) {
      std::string message = "compiled device '" + device_.id +
                            "' is not executable";
      if (!device_.reasons.empty()) {
        message += ": " + device_.reasons.front();
      }
      throw UnavailableError(message);
    }
  }

  explicit Runtime(const ArchitectureSpec& architecture)
      : Runtime(take(compile_architecture(architecture))) {}

  const CompiledDevice& device() const noexcept { return device_; }

  compute::GraphExecutionReport execute(
      const compute::ComputeGraph& workload, unsigned threads,
      std::uint64_t timeout_ms, std::string queue_id,
      std::string memory_space) const {
    DeviceWorkloadRequest request;
    request.document = compute::to_json(workload);
    request.threads = threads;
    request.timeout_ms = timeout_ms;
    request.queue_id = std::move(queue_id);
    request.memory_space = std::move(memory_space);
    return take(execute_workload(device_, request));
  }

  compute::GraphExecutionReport execute_json(
      const std::string& document, unsigned threads, std::uint64_t timeout_ms,
      std::string queue_id, std::string memory_space) const {
    DeviceWorkloadRequest request;
    request.document = document;
    request.threads = threads;
    request.timeout_ms = timeout_ms;
    request.queue_id = std::move(queue_id);
    request.memory_space = std::move(memory_space);
    return take(execute_workload(device_, request));
  }

  ExecutionReport execute_benchmark(std::string operation, std::string dtype,
                                    unsigned matrix_size, unsigned threads,
                                    std::uint64_t timeout_ms,
                                    std::string queue_id) const {
    DeviceExecutionRequest request;
    request.operation = std::move(operation);
    request.dtype = std::move(dtype);
    request.matrix_size = matrix_size;
    request.threads = threads;
    request.timeout_ms = timeout_ms;
    request.queue_id = std::move(queue_id);
    return take(execute_device(device_, request));
  }

 private:
  CompiledDevice device_;
};

}  // namespace

void bind_runtime(py::module_& module) {
  py::class_<Runtime>(module, "Runtime",
                      "Executes real workloads on a compiled artificial "
                      "device.")
      .def(py::init([](py::object value) {
             if (py::isinstance<ArchitectureSpec>(value)) {
               return std::make_unique<Runtime>(
                   value.cast<const ArchitectureSpec&>());
             }
             if (py::isinstance<CompiledDevice>(value)) {
               return std::make_unique<Runtime>(
                   value.cast<const CompiledDevice&>());
             }
             throw py::type_error(
                 "Runtime expects an Architecture or CompiledDevice");
           }),
           py::arg("device"))
      .def_property_readonly(
          "device", [](const Runtime& runtime) { return runtime.device(); },
          "The compiled device used by this runtime.")
      .def(
          "execute",
          [](const Runtime& runtime, const compute::ComputeGraph& workload,
             unsigned threads, std::uint64_t timeout_ms, std::string queue_id,
             std::string memory_space) {
            return runtime.execute(workload, threads, timeout_ms,
                                   std::move(queue_id),
                                   std::move(memory_space));
          },
          py::arg("workload"), py::arg("threads") = 0,
          py::arg("timeout_ms") = 0, py::arg("queue_id") = "",
          py::arg("memory_space") = "",
          py::call_guard<py::gil_scoped_release>(),
          "Execute an avant.workload/v1 graph on the compiled device.")
      .def(
          "execute_json",
          [](const Runtime& runtime, const std::string& document,
             unsigned threads, std::uint64_t timeout_ms, std::string queue_id,
             std::string memory_space) {
            return runtime.execute_json(document, threads, timeout_ms,
                                        std::move(queue_id),
                                        std::move(memory_space));
          },
          py::arg("document"), py::arg("threads") = 0,
          py::arg("timeout_ms") = 0, py::arg("queue_id") = "",
          py::arg("memory_space") = "",
          py::call_guard<py::gil_scoped_release>(),
          "Parse and execute an avant.workload/v1 JSON document.")
      .def(
          "execute_benchmark",
          [](const Runtime& runtime, std::string operation, std::string dtype,
             unsigned matrix_size, unsigned threads, std::uint64_t timeout_ms,
             std::string queue_id) {
            return runtime.execute_benchmark(
                std::move(operation), std::move(dtype), matrix_size, threads,
                timeout_ms, std::move(queue_id));
          },
          py::arg("operation") = "matmul", py::arg("dtype") = "uint64",
          py::arg("matrix_size") = 64, py::arg("threads") = 0,
          py::arg("timeout_ms") = 0, py::arg("queue_id") = "",
          py::call_guard<py::gil_scoped_release>(),
          "Execute the legacy deterministic compiled-device benchmark.")
      .def("__repr__", [](const Runtime& runtime) {
        return "Runtime(device='" + runtime.device().id + "', state='" +
               device_state_name(runtime.device().state) + "')";
      });
}

}  // namespace avant::python
