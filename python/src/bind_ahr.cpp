// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "avant/ahr/machine.hpp"

#include "bindings.hpp"
#include "helpers.hpp"

namespace avant::python {

void bind_ahr(py::module_& module) {
  py::enum_<ahr::OvercommitMode>(module, "OvercommitMode",
                                 "AHNR overcommit policy.")
      .value("reject", ahr::OvercommitMode::reject)
      .value("allow", ahr::OvercommitMode::allow);

  py::class_<ahr::OvercommitPolicy>(module, "AhrOvercommitPolicy")
      .def(py::init<>())
      .def_readwrite("mode", &ahr::OvercommitPolicy::mode)
      .def_readwrite("max_ratio", &ahr::OvercommitPolicy::max_ratio);

  py::class_<ahr::CpuUnitSpec>(module, "AhrCpuUnit")
      .def(py::init([](std::string id, std::string kind, unsigned vcpus,
                       unsigned threads, std::vector<std::string> operations,
                       std::vector<std::string> dtypes,
                       std::uint64_t memory_bytes,
                       std::uint64_t logical_units) {
             ahr::CpuUnitSpec unit;
             unit.id = std::move(id);
             unit.kind = std::move(kind);
             unit.vcpus = vcpus;
             unit.threads = threads;
             unit.operations = std::move(operations);
             unit.dtypes = std::move(dtypes);
             unit.memory_bytes = memory_bytes;
             unit.logical_units = logical_units;
             return unit;
           }),
           py::arg("id"), py::arg("kind") = "matrix", py::arg("vcpus") = 1,
           py::arg("threads") = 1,
           py::arg("operations") = std::vector<std::string>{"matmul"},
           py::arg("dtypes") = std::vector<std::string>{"uint64"},
           py::arg("memory_bytes") = 0, py::arg("logical_units") = 1)
      .def_readwrite("id", &ahr::CpuUnitSpec::id)
      .def_readwrite("kind", &ahr::CpuUnitSpec::kind)
      .def_readwrite("logical_units", &ahr::CpuUnitSpec::logical_units)
      .def_readwrite("vcpus", &ahr::CpuUnitSpec::vcpus)
      .def_readwrite("threads", &ahr::CpuUnitSpec::threads)
      .def_readwrite("operations", &ahr::CpuUnitSpec::operations)
      .def_readwrite("dtypes", &ahr::CpuUnitSpec::dtypes)
      .def_readwrite("memory_bytes", &ahr::CpuUnitSpec::memory_bytes);

  py::class_<ahr::MemorySpaceSpec>(module, "AhrMemorySpace")
      .def(py::init([](std::string id, std::string domain,
                       std::uint64_t bytes, std::size_t alignment,
                       bool local, std::string provenance) {
             ahr::MemorySpaceSpec space;
             space.id = std::move(id);
             space.domain = std::move(domain);
             space.bytes = bytes;
             space.alignment = alignment;
             space.local = local;
             space.provenance = std::move(provenance);
             return space;
           }),
           py::arg("id"), py::arg("domain") = "host_ram", py::arg("bytes"),
           py::arg("alignment") = 64, py::arg("local") = true,
           py::arg("provenance") = "declared")
      .def_readwrite("id", &ahr::MemorySpaceSpec::id)
      .def_readwrite("domain", &ahr::MemorySpaceSpec::domain)
      .def_readwrite("bytes", &ahr::MemorySpaceSpec::bytes)
      .def_readwrite("alignment", &ahr::MemorySpaceSpec::alignment)
      .def_readwrite("local", &ahr::MemorySpaceSpec::local)
      .def_readwrite("provenance", &ahr::MemorySpaceSpec::provenance);

  py::class_<ahr::GpuSpec>(module, "AhrGpu")
      .def(py::init<>())
      .def_readwrite("enabled", &ahr::GpuSpec::enabled)
      .def_readwrite("id", &ahr::GpuSpec::id)
      .def_readwrite("logical_units", &ahr::GpuSpec::logical_units)
      .def_readwrite("backend", &ahr::GpuSpec::backend)
      .def_readwrite("vram_bytes", &ahr::GpuSpec::vram_bytes)
      .def_readwrite("compute_units", &ahr::GpuSpec::compute_units)
      .def_readwrite("threads", &ahr::GpuSpec::threads)
      .def_readwrite("operations", &ahr::GpuSpec::operations)
      .def_readwrite("dtypes", &ahr::GpuSpec::dtypes);

  py::class_<ahr::StorageSpec>(module, "AhrStorage")
      .def(py::init<>())
      .def_readwrite("id", &ahr::StorageSpec::id)
      .def_readwrite("kind", &ahr::StorageSpec::kind)
      .def_readwrite("bytes", &ahr::StorageSpec::bytes)
      .def_readwrite("backing", &ahr::StorageSpec::backing)
      .def_readwrite("required", &ahr::StorageSpec::required)
      .def_readwrite("provenance", &ahr::StorageSpec::provenance);

  py::class_<ahr::InterconnectSpec>(module, "AhrInterconnect")
      .def(py::init<>())
      .def_readwrite("id", &ahr::InterconnectSpec::id)
      .def_readwrite("from", &ahr::InterconnectSpec::from)
      .def_readwrite("to", &ahr::InterconnectSpec::to)
      .def_readwrite("mechanism", &ahr::InterconnectSpec::mechanism)
      .def_readwrite("synchronization",
                     &ahr::InterconnectSpec::synchronization)
      .def_readwrite("local", &ahr::InterconnectSpec::local);

  py::class_<ahr::QueueSpec>(module, "AhrQueue")
      .def(py::init<>())
      .def_readwrite("id", &ahr::QueueSpec::id)
      .def_readwrite("depth", &ahr::QueueSpec::depth)
      .def_readwrite("policy", &ahr::QueueSpec::policy);

  py::class_<ahr::MachineSpec>(module, "AhrMachineSpec",
                               "An avant.ahr/v1 artificial machine.")
      .def(py::init<>())
      .def_readwrite("schema", &ahr::MachineSpec::schema)
      .def_readwrite("id", &ahr::MachineSpec::id)
      .def_readwrite("kind", &ahr::MachineSpec::kind)
      .def_readwrite("backend", &ahr::MachineSpec::backend)
      .def_readwrite("workload", &ahr::MachineSpec::workload)
      .def_readwrite("scheduling_policy",
                     &ahr::MachineSpec::scheduling_policy)
      .def_readwrite("isolation", &ahr::MachineSpec::isolation)
      .def_readwrite("overcommit", &ahr::MachineSpec::overcommit)
      .def_readwrite("cpu_units", &ahr::MachineSpec::cpu_units)
      .def_readwrite("memory_spaces", &ahr::MachineSpec::memory_spaces)
      .def_readwrite("gpu", &ahr::MachineSpec::gpu)
      .def_readwrite("storage", &ahr::MachineSpec::storage)
      .def_readwrite("interconnects", &ahr::MachineSpec::interconnects)
      .def_readwrite("queues", &ahr::MachineSpec::queues);

  py::class_<ahr::HostCapacity>(module, "AhrHostCapacity")
      .def_readonly("logical_cores", &ahr::HostCapacity::logical_cores)
      .def_readonly("affinity_cores", &ahr::HostCapacity::affinity_cores)
      .def_readonly("effective_cores", &ahr::HostCapacity::effective_cores)
      .def_readonly("memory_total_bytes",
                    &ahr::HostCapacity::memory_total_bytes)
      .def_readonly("memory_available_bytes",
                    &ahr::HostCapacity::memory_available_bytes);

  py::class_<ahr::ArtificialCapacity>(module, "AhrArtificialCapacity")
      .def_readonly("logical_units", &ahr::ArtificialCapacity::logical_units)
      .def_readonly("gpu_units", &ahr::ArtificialCapacity::gpu_units)
      .def_readonly("vcpus", &ahr::ArtificialCapacity::vcpus)
      .def_readonly("requested_worker_threads",
                    &ahr::ArtificialCapacity::requested_worker_threads)
      .def_readonly("memory_bytes", &ahr::ArtificialCapacity::memory_bytes)
      .def_readonly("vram_bytes", &ahr::ArtificialCapacity::vram_bytes)
      .def_readonly("storage_bytes", &ahr::ArtificialCapacity::storage_bytes);

  py::class_<ahr::BackedCapacity>(module, "AhrBackedCapacity")
      .def_readonly("worker_threads", &ahr::BackedCapacity::worker_threads)
      .def_readonly("memory_bytes", &ahr::BackedCapacity::memory_bytes)
      .def_readonly("vram_bytes", &ahr::BackedCapacity::vram_bytes)
      .def_readonly("allocated_memory_bytes",
                    &ahr::BackedCapacity::allocated_memory_bytes)
      .def_readonly("available_memory_bytes",
                    &ahr::BackedCapacity::available_memory_bytes);

  py::class_<ahr::UnavailableCapacity>(module, "AhrUnavailableCapacity")
      .def_readonly("worker_threads",
                    &ahr::UnavailableCapacity::worker_threads)
      .def_readonly("memory_bytes", &ahr::UnavailableCapacity::memory_bytes)
      .def_readonly("vram_bytes", &ahr::UnavailableCapacity::vram_bytes)
      .def_readonly("storage_bytes",
                    &ahr::UnavailableCapacity::storage_bytes);

  py::class_<ahr::ExecutionCapacity>(module, "AhrExecutionCapacity")
      .def_readonly("backend", &ahr::ExecutionCapacity::backend)
      .def_readonly("execution_class",
                    &ahr::ExecutionCapacity::execution_class)
      .def_readonly("available", &ahr::ExecutionCapacity::available)
      .def_readonly("software_emulation",
                    &ahr::ExecutionCapacity::software_emulation);

  py::class_<ahr::CapacityReport>(module, "AhrCapacity",
                                  "Four separate AHNR capacity concepts.")
      .def_readonly("schema", &ahr::CapacityReport::schema)
      .def_readonly("host", &ahr::CapacityReport::host)
      .def_readonly("artificial", &ahr::CapacityReport::artificial)
      .def_readonly("backed", &ahr::CapacityReport::backed)
      .def_readonly("unavailable", &ahr::CapacityReport::unavailable)
      .def_readonly("execution", &ahr::CapacityReport::execution)
      .def_readonly("overcommit_enabled",
                    &ahr::CapacityReport::overcommit_enabled)
      .def_readonly("overcommit_ratio",
                    &ahr::CapacityReport::overcommit_ratio)
      .def_readonly("overcommit_policy",
                    &ahr::CapacityReport::overcommit_policy);

  py::class_<ahr::ValidationIssue>(module, "AhrValidationIssue")
      .def_readonly("code", &ahr::ValidationIssue::code)
      .def_readonly("field", &ahr::ValidationIssue::field)
      .def_readonly("message", &ahr::ValidationIssue::message);

  py::class_<ahr::ValidationReport>(module, "AhrValidation",
                                    "AHNR validation report.")
      .def_readonly("schema", &ahr::ValidationReport::schema)
      .def_readonly("machine_id", &ahr::ValidationReport::machine_id)
      .def_readonly("valid", &ahr::ValidationReport::valid)
      .def_readonly("errors", &ahr::ValidationReport::errors)
      .def_readonly("warnings", &ahr::ValidationReport::warnings)
      .def_readonly("capacity", &ahr::ValidationReport::capacity)
      .def_readonly("limitations", &ahr::ValidationReport::limitations);

  py::class_<ahr::MachineBuildResult>(module, "AhrMachineBuild",
                                      "AHNR build result.")
      .def_readonly("schema", &ahr::MachineBuildResult::schema)
      .def_readonly("accepted", &ahr::MachineBuildResult::accepted)
      .def_readonly("spec", &ahr::MachineBuildResult::spec)
      .def_readonly("validation", &ahr::MachineBuildResult::validation)
      .def_readonly("device", &ahr::MachineBuildResult::device)
      .def_readonly("limitations", &ahr::MachineBuildResult::limitations);

  module.def(
      "parse_ahr_machine",
      [](const std::string& document) {
        return take(ahr::parse_machine_spec(document));
      },
      py::arg("document"), "Parse an avant.ahr/v1 machine document.");
  module.def(
      "ahr_machine_to_json",
      [](const ahr::MachineSpec& spec) { return ahr::to_json(spec); },
      py::arg("spec"), "Serialize an AHNR machine specification.");
  module.def(
      "validate_ahr_machine",
      [](const ahr::MachineSpec& spec) {
        return take(ahr::validate_machine_spec(spec));
      },
      py::arg("spec"),
      "Validate an AHNR machine against measured host capacity.");
  module.def(
      "build_ahr_machine",
      [](const ahr::MachineSpec& spec) { return take(ahr::build_machine(spec)); },
      py::arg("spec"), "Build an AHNR machine.");
  module.def(
      "ahr_validation_to_json",
      [](const ahr::ValidationReport& report) { return ahr::to_json(report); },
      py::arg("report"), "Serialize an AHNR validation report.");
  module.def(
      "ahr_capacity_to_json",
      [](const ahr::CapacityReport& capacity) {
        return ahr::to_json(capacity);
      },
      py::arg("capacity"), "Serialize an AHNR capacity report.");
  module.def(
      "ahr_build_to_json",
      [](const ahr::MachineBuildResult& result) {
        return ahr::to_json(result);
      },
      py::arg("result"), "Serialize an AHNR build report.");
  module.def(
      "execute_ahr_machine",
      [](const ahr::MachineBuildResult& machine, std::string operation,
         std::string dtype, unsigned matrix_size, unsigned threads,
         std::uint64_t timeout_ms) {
        DeviceExecutionRequest request;
        request.operation = std::move(operation);
        request.dtype = std::move(dtype);
        request.matrix_size = matrix_size;
        request.threads = threads;
        request.timeout_ms = timeout_ms;
        return take(ahr::execute_machine(machine, request));
      },
      py::arg("machine"), py::arg("operation") = "matmul",
      py::arg("dtype") = "uint64", py::arg("matrix_size") = 16,
      py::arg("threads") = 1, py::arg("timeout_ms") = 0,
      py::call_guard<py::gil_scoped_release>(),
      "Execute one operation on an accepted AHNR machine.");
}

}  // namespace avant::python
