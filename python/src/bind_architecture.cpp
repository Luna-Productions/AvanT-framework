// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "bindings.hpp"
#include "helpers.hpp"

namespace avant::python {

void bind_architecture(py::module_& module) {
  py::enum_<ProcessingUnitKind>(module, "ProcessingUnitKind",
                                "Logical processing-unit kind.")
      .value("general", ProcessingUnitKind::general)
      .value("matrix", ProcessingUnitKind::matrix)
      .value("tensor", ProcessingUnitKind::tensor)
      .value("vector", ProcessingUnitKind::vector)
      .value("parallel", ProcessingUnitKind::parallel)
      .value("reduction", ProcessingUnitKind::reduction)
      .value("transform", ProcessingUnitKind::transform)
      .value("specialized", ProcessingUnitKind::specialized);

  py::enum_<DeviceState>(module, "DeviceState", "Artificial device lifecycle.")
      .value("defined", DeviceState::defined)
      .value("configured", DeviceState::configured)
      .value("available", DeviceState::available)
      .value("reserved", DeviceState::reserved)
      .value("busy", DeviceState::busy)
      .value("unavailable", DeviceState::unavailable)
      .value("failed", DeviceState::failed)
      .value("retired", DeviceState::retired);

  py::class_<ProcessingUnitSpec>(module, "ProcessingUnit",
                                 "A declarative processing unit.")
      .def(py::init([](std::string id, std::string kind, unsigned count,
                       unsigned threads, std::vector<std::string> operations,
                       std::vector<std::string> dtypes,
                       std::vector<std::string> input_types,
                       std::vector<std::string> output_types,
                       std::string execution, std::string parallelism,
                       std::uint64_t memory_bytes, std::string provenance,
                       std::string measurement,
                       std::uint64_t logical_units) {
             if (id.empty()) {
               throw InvalidArgumentError(
                   "processing unit id must not be empty");
             }
             ProcessingUnitSpec unit;
             unit.id = std::move(id);
             unit.kind = unit_kind_from_string(kind);
             unit.count = count;
             unit.logical_units = logical_units;
             unit.threads = threads;
             unit.operations = std::move(operations);
             unit.dtypes = std::move(dtypes);
             unit.input_types = std::move(input_types);
             unit.output_types = std::move(output_types);
             unit.execution = std::move(execution);
             unit.parallelism = std::move(parallelism);
             unit.memory_bytes = memory_bytes;
             unit.provenance = std::move(provenance);
             unit.measurement = std::move(measurement);
             return unit;
           }),
           py::arg("id"), py::arg("kind") = "matrix", py::arg("count") = 1,
           py::arg("threads") = 1,
           py::arg("operations") = std::vector<std::string>{"matmul"},
           py::arg("dtypes") = std::vector<std::string>{"uint64"},
           py::arg("input_types") = std::vector<std::string>{"tensor"},
           py::arg("output_types") = std::vector<std::string>{"tensor"},
           py::arg("execution") = "auto", py::arg("parallelism") = "data",
           py::arg("memory_bytes") = 0, py::arg("provenance") = "declared",
           py::arg("measurement") = "unmeasured",
           py::arg("logical_units") = 1)
      .def_readwrite("id", &ProcessingUnitSpec::id)
      .def_property(
          "kind",
          [](const ProcessingUnitSpec& unit) {
            return std::string(processing_unit_kind_name(unit.kind));
          },
          [](ProcessingUnitSpec& unit, const std::string& kind) {
            unit.kind = unit_kind_from_string(kind);
          })
      .def_readwrite("count", &ProcessingUnitSpec::count)
      .def_readwrite("logical_units", &ProcessingUnitSpec::logical_units)
      .def_readwrite("threads", &ProcessingUnitSpec::threads)
      .def_readwrite("operations", &ProcessingUnitSpec::operations)
      .def_readwrite("dtypes", &ProcessingUnitSpec::dtypes)
      .def_readwrite("input_types", &ProcessingUnitSpec::input_types)
      .def_readwrite("output_types", &ProcessingUnitSpec::output_types)
      .def_readwrite("execution", &ProcessingUnitSpec::execution)
      .def_readwrite("parallelism", &ProcessingUnitSpec::parallelism)
      .def_readwrite("memory_bytes", &ProcessingUnitSpec::memory_bytes)
      .def_readwrite("provenance", &ProcessingUnitSpec::provenance)
      .def_readwrite("measurement", &ProcessingUnitSpec::measurement)
      .def("__repr__", [](const ProcessingUnitSpec& unit) {
        return "ProcessingUnit(id='" + unit.id + "', kind='" +
               processing_unit_kind_name(unit.kind) +
               "', operations=" + std::to_string(unit.operations.size()) +
               ")";
      });

  py::class_<MemorySpaceSpec>(module, "MemorySpace",
                              "A declarative memory space.")
      .def(py::init([](std::string id, std::string domain,
                       std::string backing, std::uint64_t bytes,
                       std::size_t alignment, bool local, std::string owner,
                       std::string controller, std::string provenance,
                       bool measured) {
             if (id.empty()) {
               throw InvalidArgumentError("memory space id must not be empty");
             }
             MemorySpaceSpec space;
             space.id = std::move(id);
             space.domain = std::move(domain);
             space.backing = std::move(backing);
             space.bytes = bytes;
             space.alignment = alignment;
             space.local = local;
             space.owner = std::move(owner);
             space.controller = std::move(controller);
             space.provenance = std::move(provenance);
             space.measured = measured;
             return space;
           }),
           py::arg("id"), py::arg("domain") = "host_ram",
           py::arg("backing") = "host", py::arg("bytes") = 0,
           py::arg("alignment") = 64, py::arg("local") = true,
           py::arg("owner") = "", py::arg("controller") = "",
           py::arg("provenance") = "declared", py::arg("measured") = false)
      .def_readwrite("id", &MemorySpaceSpec::id)
      .def_readwrite("domain", &MemorySpaceSpec::domain)
      .def_readwrite("backing", &MemorySpaceSpec::backing)
      .def_readwrite("bytes", &MemorySpaceSpec::bytes)
      .def_readwrite("alignment", &MemorySpaceSpec::alignment)
      .def_readwrite("local", &MemorySpaceSpec::local)
      .def_readwrite("owner", &MemorySpaceSpec::owner)
      .def_readwrite("controller", &MemorySpaceSpec::controller)
      .def_readwrite("provenance", &MemorySpaceSpec::provenance)
      .def_readwrite("measured", &MemorySpaceSpec::measured)
      .def("__repr__", [](const MemorySpaceSpec& space) {
        return "MemorySpace(id='" + space.id + "', domain='" + space.domain +
               "', bytes=" + std::to_string(space.bytes) + ")";
      });

  py::class_<InterconnectSpec>(module, "Interconnect",
                               "A declared local interconnect.")
      .def(py::init([](std::string id, std::string from, std::string to,
                       std::string mechanism, std::string synchronization,
                       bool local, std::uint64_t bandwidth_bytes_per_second,
                       std::uint64_t latency_ns, bool measured) {
             if (id.empty()) {
               throw InvalidArgumentError("interconnect id must not be empty");
             }
             InterconnectSpec link;
             link.id = std::move(id);
             link.from = std::move(from);
             link.to = std::move(to);
             link.mechanism = std::move(mechanism);
             link.synchronization = std::move(synchronization);
             link.local = local;
             link.bandwidth_bytes_per_second = bandwidth_bytes_per_second;
             link.latency_ns = latency_ns;
             link.measured = measured;
             return link;
           }),
           py::arg("id"), py::arg("from_id"), py::arg("to_id"),
           py::arg("mechanism") = "host_memcpy",
           py::arg("synchronization") = "synchronous", py::arg("local") = true,
           py::arg("bandwidth_bytes_per_second") = 0,
           py::arg("latency_ns") = 0, py::arg("measured") = false)
      .def_readwrite("id", &InterconnectSpec::id)
      .def_property("source", [](const InterconnectSpec& link) {
        return link.from;
      }, [](InterconnectSpec& link, const std::string& value) {
        link.from = value;
      })
      .def_property("target", [](const InterconnectSpec& link) {
        return link.to;
      }, [](InterconnectSpec& link, const std::string& value) {
        link.to = value;
      })
      .def_readwrite("mechanism", &InterconnectSpec::mechanism)
      .def_readwrite("synchronization", &InterconnectSpec::synchronization)
      .def_readwrite("local", &InterconnectSpec::local)
      .def_readwrite("bandwidth_bytes_per_second",
                     &InterconnectSpec::bandwidth_bytes_per_second)
      .def_readwrite("latency_ns", &InterconnectSpec::latency_ns)
      .def_readwrite("measured", &InterconnectSpec::measured)
      .def("__repr__", [](const InterconnectSpec& link) {
        return "Interconnect(id='" + link.id + "', source='" + link.from +
               "', target='" + link.to + "')";
      });

  py::class_<ExecutionQueueSpec>(module, "ExecutionQueue",
                                 "A declared execution queue.")
      .def(py::init([](std::string id, unsigned depth, std::string policy) {
             if (id.empty()) {
               throw InvalidArgumentError("execution queue id must not be empty");
             }
             ExecutionQueueSpec queue;
             queue.id = std::move(id);
             queue.depth = depth;
             queue.policy = std::move(policy);
             return queue;
           }),
           py::arg("id"), py::arg("depth") = 1, py::arg("policy") = "fifo")
      .def_readwrite("id", &ExecutionQueueSpec::id)
      .def_readwrite("depth", &ExecutionQueueSpec::depth)
      .def_readwrite("policy", &ExecutionQueueSpec::policy);

  py::class_<ArchitectureSpec>(module, "Architecture",
                               "A declarative avant.architecture/v1 document.")
      .def(py::init([](std::string id, std::string kind,
                       std::string provenance, std::string workload,
                       std::string backend_id) {
             if (id.empty()) {
               throw InvalidArgumentError("architecture id must not be empty");
             }
             ArchitectureSpec spec;
             spec.schema = std::string(kArchitectureSchema);
             spec.id = std::move(id);
             spec.kind = std::move(kind);
             spec.provenance = std::move(provenance);
             spec.workload = std::move(workload);
             spec.backend_id = std::move(backend_id);
             return spec;
           }),
           py::arg("id"), py::arg("kind") = "cpu",
           py::arg("provenance") = "physical",
           py::arg("workload") = "general",
           py::arg("backend_id") = "cpu-matmul")
      .def_static(
          "from_json",
          [](const std::string& text) { return take(parse_architecture(text)); },
          py::arg("text"),
          "Parse an avant.architecture/v1 document.")
      .def_static(
          "load",
          [](const std::string& path) {
            return take(parse_architecture(read_text_file(path)));
          },
          py::arg("path"), "Read and parse an avant.architecture/v1 file.")
      .def_readonly("schema", &ArchitectureSpec::schema)
      .def_readwrite("id", &ArchitectureSpec::id)
      .def_readwrite("kind", &ArchitectureSpec::kind)
      .def_readwrite("provenance", &ArchitectureSpec::provenance)
      .def_readwrite("workload", &ArchitectureSpec::workload)
      .def_readwrite("backend_id", &ArchitectureSpec::backend_id)
      .def_property(
          "backend",
          [](const ArchitectureSpec& spec) { return spec.backend_id; },
          [](ArchitectureSpec& spec, const std::string& value) {
            spec.backend_id = value;
          })
      .def_readonly("processing_units", &ArchitectureSpec::processing_units)
      .def_readonly("memory_spaces", &ArchitectureSpec::memory_spaces)
      .def_readonly("interconnects", &ArchitectureSpec::interconnects)
      .def_readonly("queues", &ArchitectureSpec::queues)
      .def_readwrite("scheduling_policy",
                     &ArchitectureSpec::scheduling_policy)
      .def_readwrite("isolation", &ArchitectureSpec::isolation)
      .def("add_processing_unit",
           [](ArchitectureSpec& self, const ProcessingUnitSpec& unit)
               -> ArchitectureSpec& {
             if (unit.id.empty()) {
               throw InvalidArgumentError(
                   "processing unit id must not be empty");
             }
             self.processing_units.push_back(unit);
             return self;
           },
           py::arg("unit"), py::return_value_policy::reference_internal)
      .def("add_memory_space",
           [](ArchitectureSpec& self, const MemorySpaceSpec& space)
               -> ArchitectureSpec& {
             if (space.id.empty()) {
               throw InvalidArgumentError(
                   "memory space id must not be empty");
             }
             MemorySpaceSpec copy = space;
             if (copy.owner.empty()) {
               copy.owner = self.id;
             }
             self.memory_spaces.push_back(std::move(copy));
             return self;
           },
           py::arg("space"), py::return_value_policy::reference_internal)
      .def("add_interconnect",
           [](ArchitectureSpec& self, const InterconnectSpec& link)
               -> ArchitectureSpec& {
             if (link.id.empty()) {
               throw InvalidArgumentError(
                   "interconnect id must not be empty");
             }
             self.interconnects.push_back(link);
             return self;
           },
           py::arg("link"), py::return_value_policy::reference_internal)
      .def("add_queue",
           [](ArchitectureSpec& self, const ExecutionQueueSpec& queue)
               -> ArchitectureSpec& {
             if (queue.id.empty()) {
               throw InvalidArgumentError(
                   "execution queue id must not be empty");
             }
             self.queues.push_back(queue);
             return self;
           },
           py::arg("queue"), py::return_value_policy::reference_internal)
      .def("to_json",
           [](const ArchitectureSpec& spec) { return to_json(spec); })
      .def("compile",
           [](const ArchitectureSpec& spec) {
             return take(compile_architecture(spec));
           },
           py::call_guard<py::gil_scoped_release>(),
           "Compile and validate the architecture into a device.")
      .def("__repr__", [](const ArchitectureSpec& spec) {
        return "Architecture(id='" + spec.id + "', kind='" + spec.kind +
               "', units=" + std::to_string(spec.processing_units.size()) +
               ", memory_spaces=" +
               std::to_string(spec.memory_spaces.size()) + ")";
      });

  py::class_<CompiledProcessingUnit>(module, "CompiledProcessingUnit",
                                     "A compiled processing unit.")
      .def_readonly("id", &CompiledProcessingUnit::id)
      .def_property_readonly("kind", [](const CompiledProcessingUnit& unit) {
        return std::string(processing_unit_kind_name(unit.kind));
      })
      .def_readonly("count", &CompiledProcessingUnit::count)
      .def_readonly("logical_units", &CompiledProcessingUnit::logical_units)
      .def_readonly("threads", &CompiledProcessingUnit::threads)
      .def_readonly("operations", &CompiledProcessingUnit::operations)
      .def_readonly("dtypes", &CompiledProcessingUnit::dtypes)
      .def_readonly("input_types", &CompiledProcessingUnit::input_types)
      .def_readonly("output_types", &CompiledProcessingUnit::output_types)
      .def_readonly("parallelism", &CompiledProcessingUnit::parallelism)
      .def_readonly("memory_requirement_bytes",
                    &CompiledProcessingUnit::memory_requirement_bytes)
      .def_readonly("provenance", &CompiledProcessingUnit::provenance)
      .def_readonly("measurement", &CompiledProcessingUnit::measurement)
      .def_readonly("backend", &CompiledProcessingUnit::backend)
      .def_readonly("executable", &CompiledProcessingUnit::executable)
      .def_readonly("reasons", &CompiledProcessingUnit::reasons)
      .def_readonly("detail", &CompiledProcessingUnit::detail);

  py::class_<CompiledMemorySpace>(module, "CompiledMemorySpace",
                                  "A compiled memory space.")
      .def_readonly("id", &CompiledMemorySpace::id)
      .def_readonly("domain", &CompiledMemorySpace::domain)
      .def_readonly("backing", &CompiledMemorySpace::backing)
      .def_readonly("bytes", &CompiledMemorySpace::bytes)
      .def_readonly("alignment", &CompiledMemorySpace::alignment)
      .def_readonly("local", &CompiledMemorySpace::local)
      .def_readonly("owner", &CompiledMemorySpace::owner)
      .def_readonly("controller", &CompiledMemorySpace::controller)
      .def_readonly("provenance", &CompiledMemorySpace::provenance)
      .def_readonly("measured", &CompiledMemorySpace::measured)
      .def_readonly("host_backed", &CompiledMemorySpace::host_backed)
      .def_readonly("available", &CompiledMemorySpace::available)
      .def_readonly("allocator", &CompiledMemorySpace::allocator)
      .def_readonly("detail", &CompiledMemorySpace::detail);

  py::class_<CompiledInterconnect>(module, "CompiledInterconnect",
                                   "A compiled interconnect.")
      .def_readonly("id", &CompiledInterconnect::id)
      .def_readonly("source", &CompiledInterconnect::from)
      .def_readonly("target", &CompiledInterconnect::to)
      .def_readonly("mechanism", &CompiledInterconnect::mechanism)
      .def_readonly("synchronization",
                    &CompiledInterconnect::synchronization)
      .def_readonly("local", &CompiledInterconnect::local)
      .def_readonly("bandwidth_bytes_per_second",
                    &CompiledInterconnect::bandwidth_bytes_per_second)
      .def_readonly("latency_ns", &CompiledInterconnect::latency_ns)
      .def_readonly("measured", &CompiledInterconnect::measured)
      .def_readonly("supported", &CompiledInterconnect::supported)
      .def_readonly("detail", &CompiledInterconnect::detail);

  py::class_<CompiledQueue>(module, "CompiledQueue", "A compiled queue.")
      .def_readonly("id", &CompiledQueue::id)
      .def_readonly("depth", &CompiledQueue::depth)
      .def_readonly("policy", &CompiledQueue::policy)
      .def_readonly("available", &CompiledQueue::available)
      .def_readonly("detail", &CompiledQueue::detail);

  py::class_<CompiledDevice>(module, "CompiledDevice",
                             "A validated composition of units, memory, "
                             "interconnects and queues.")
      .def_readonly("schema", &CompiledDevice::schema)
      .def_readonly("generated_at", &CompiledDevice::generated_at)
      .def_readonly("id", &CompiledDevice::id)
      .def_readonly("kind", &CompiledDevice::kind)
      .def_readonly("provenance", &CompiledDevice::provenance)
      .def_readonly("workload", &CompiledDevice::workload)
      .def_readonly("backend", &CompiledDevice::backend)
      .def_readonly("execution_class", &CompiledDevice::execution_class)
      .def_readonly("executor", &CompiledDevice::executor)
      .def_readonly("executable", &CompiledDevice::executable)
      .def_readonly("software_emulation",
                    &CompiledDevice::software_emulation)
      .def_property_readonly("state", [](const CompiledDevice& device) {
        return std::string(device_state_name(device.state));
      })
      .def_readonly("worker_threads", &CompiledDevice::worker_threads)
      .def_readonly("scheduling_policy",
                    &CompiledDevice::scheduling_policy)
      .def_readonly("isolation", &CompiledDevice::isolation)
      .def_readonly("processing_units",
                    &CompiledDevice::processing_units)
      .def_readonly("memory_spaces", &CompiledDevice::memory_spaces)
      .def_readonly("interconnects", &CompiledDevice::interconnects)
      .def_readonly("queues", &CompiledDevice::queues)
      .def_readonly("reasons", &CompiledDevice::reasons)
      .def_readonly("warnings", &CompiledDevice::warnings)
      .def_readonly("limitations", &CompiledDevice::limitations)
      .def("to_json", [](const CompiledDevice& device) {
        return to_json(device);
      })
      .def("__repr__", [](const CompiledDevice& device) {
        return "CompiledDevice(id='" + device.id + "', state='" +
               device_state_name(device.state) +
               "', executable=" + (device.executable ? "True" : "False") +
               ")";
      });
}

}  // namespace avant::python
