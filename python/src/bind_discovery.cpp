// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <string>
#include <utility>
#include <vector>

#include "bindings.hpp"
#include "helpers.hpp"

namespace avant::python {

void bind_discovery(py::module_& module) {
  py::class_<HostMemory>(module, "HostMemory",
                         "Measured host and process-effective memory.")
      .def_readonly("total_bytes", &HostMemory::total_bytes)
      .def_readonly("available_bytes", &HostMemory::available_bytes)
      .def_readonly("total_known", &HostMemory::total_known)
      .def_readonly("available_known", &HostMemory::available_known)
      .def_readonly("effective_total_bytes", &HostMemory::effective_total_bytes)
      .def_readonly("effective_available_bytes",
                    &HostMemory::effective_available_bytes)
      .def_readonly("memory_limited", &HostMemory::memory_limited)
      .def_readonly("current_usage_bytes", &HostMemory::current_usage_bytes)
      .def_readonly("usage_known", &HostMemory::usage_known)
      .def_readonly("limit_source", &HostMemory::limit_source);

  py::class_<CpuInfo>(module, "CpuInfo",
                      "Measured physical and process-effective CPU capacity.")
      .def_readonly("architecture", &CpuInfo::architecture)
      .def_readonly("logical_cores", &CpuInfo::logical_cores)
      .def_readonly("affinity_cores", &CpuInfo::affinity_cores)
      .def_readonly("effective_cores", &CpuInfo::effective_cores)
      .def_readonly("cpu_quota_limited", &CpuInfo::cpu_quota_limited)
      .def_readonly("cpu_quota_us", &CpuInfo::cpu_quota_us)
      .def_readonly("cpu_period_us", &CpuInfo::cpu_period_us)
      .def_readonly("cpu_limit_source", &CpuInfo::cpu_limit_source)
      .def_readonly("affinity_source", &CpuInfo::affinity_source)
      .def_readonly("features", &CpuInfo::features)
      .def_readonly("feature_source", &CpuInfo::feature_source)
      .def_property_readonly(
          "host_memory",
          [](const CpuInfo& info) { return info.host_memory; })
      .def("__repr__", [](const CpuInfo& info) {
        return "CpuInfo(architecture='" + info.architecture +
               "', logical_cores=" + std::to_string(info.logical_cores) +
               ", effective_cores=" + std::to_string(info.effective_cores) +
               ")";
      });

  py::class_<PhysicalGpu>(module, "PhysicalGpu",
                          "A physical display controller discovered on the "
                          "host, without an execution backend claim.")
      .def_readonly("id", &PhysicalGpu::id)
      .def_readonly("pci_address", &PhysicalGpu::pci_address)
      .def_readonly("vendor_id", &PhysicalGpu::vendor_id)
      .def_readonly("device_id", &PhysicalGpu::device_id)
      .def_readonly("class_code", &PhysicalGpu::class_code)
      .def_readonly("driver", &PhysicalGpu::driver)
      .def_readonly("render_node", &PhysicalGpu::render_node)
      .def_readonly("vram_bytes", &PhysicalGpu::vram_bytes)
      .def_readonly("vram_known", &PhysicalGpu::vram_known)
      .def_readonly("provenance", &PhysicalGpu::provenance)
      .def_readonly("detail", &PhysicalGpu::detail);

  py::class_<GpuReport>(module, "GpuReport",
                        "Measured physical GPU discovery report.")
      .def_static(
          "discover",
          [] { return take(discover_gpus()); },
          py::call_guard<py::gil_scoped_release>(),
          "Discover physical display controllers without claiming a GPU "
          "execution backend.")
      .def_readonly("schema", &GpuReport::schema)
      .def_readonly("generated_at", &GpuReport::generated_at)
      .def_readonly("os", &GpuReport::os)
      .def_readonly("source", &GpuReport::source)
      .def_readonly("physical_gpus", &GpuReport::physical_gpus)
      .def_readonly("limitations", &GpuReport::limitations)
      .def("to_json", [](const GpuReport& report) { return to_json(report); });

  py::class_<BackendCapability>(module, "BackendCapability",
                                "One measured execution backend.")
      .def_readonly("id", &BackendCapability::id)
      .def_readonly("available", &BackendCapability::available)
      .def_readonly("detail", &BackendCapability::detail);

  py::class_<CapabilityReport>(module, "Capabilities",
                               "Measured host capabilities and backends.")
      .def_static(
          "discover",
          [] { return take(discover_capabilities()); },
          py::call_guard<py::gil_scoped_release>(),
          "Measure host CPU, memory and available execution backends.")
      .def_readonly("schema", &CapabilityReport::schema)
      .def_readonly("generated_at", &CapabilityReport::generated_at)
      .def_readonly("os", &CapabilityReport::os)
      .def_readonly("architecture", &CapabilityReport::architecture)
      .def_property_readonly(
          "cpu", [](const CapabilityReport& report) { return report.cpu; })
      .def_readonly("gpus", &CapabilityReport::gpus)
      .def_readonly("backends", &CapabilityReport::backends)
      .def_readonly("limitations", &CapabilityReport::limitations)
      .def("to_json", [](const CapabilityReport& report) {
        return to_json(report);
      })
      .def("__repr__", [](const CapabilityReport& report) {
        return "Capabilities(os='" + report.os + "', architecture='" +
               report.architecture + "', backends=" +
               std::to_string(report.backends.size()) + ")";
      });

  py::class_<ComputePool>(module, "ComputePool",
                          "A logical compute pool backed by measured capacity.")
      .def_readonly("id", &ComputePool::id)
      .def_readonly("kind", &ComputePool::kind)
      .def_readonly("unit", &ComputePool::unit)
      .def_readonly("backend", &ComputePool::backend)
      .def_readonly("source", &ComputePool::source)
      .def_readonly("physical_source", &ComputePool::physical_source)
      .def_readonly("total_units", &ComputePool::total_units)
      .def_readonly("available_units", &ComputePool::available_units)
      .def_readonly("effective_units", &ComputePool::effective_units)
      .def_readonly("declared_units", &ComputePool::declared_units)
      .def_readonly("capacity_source", &ComputePool::capacity_source)
      .def_readonly("parent_id", &ComputePool::parent_id)
      .def_readonly("artificial", &ComputePool::artificial)
      .def_readonly("available", &ComputePool::available)
      .def_readonly("workloads", &ComputePool::workloads)
      .def_readonly("framework_adapters", &ComputePool::framework_adapters)
      .def_readonly("detail", &ComputePool::detail);

  py::class_<MemoryPool>(module, "MemoryPool",
                         "A logical memory pool with an explicit domain.")
      .def_readonly("id", &MemoryPool::id)
      .def_readonly("domain", &MemoryPool::domain)
      .def_readonly("source", &MemoryPool::source)
      .def_readonly("total_bytes", &MemoryPool::total_bytes)
      .def_readonly("available_bytes", &MemoryPool::available_bytes)
      .def_readonly("effective_total_bytes", &MemoryPool::effective_total_bytes)
      .def_readonly("declared_bytes", &MemoryPool::declared_bytes)
      .def_readonly("limit_source", &MemoryPool::limit_source)
      .def_readonly("parent_id", &MemoryPool::parent_id)
      .def_readonly("artificial", &MemoryPool::artificial)
      .def_readonly("available", &MemoryPool::available)
      .def_readonly("virtualized", &MemoryPool::virtualized)
      .def_readonly("detail", &MemoryPool::detail);

  py::class_<FrameworkAdapter>(module, "FrameworkAdapter",
                               "A framework adapter reported by the fabric.")
      .def_readonly("id", &FrameworkAdapter::id)
      .def_readonly("status", &FrameworkAdapter::status)
      .def_readonly("detail", &FrameworkAdapter::detail);

  py::class_<FabricReport>(module, "Fabric",
                           "The measured logical fabric of the local host.")
      .def_static(
          "discover",
          [] { return take(discover_fabric()); },
          py::call_guard<py::gil_scoped_release>(),
          "Discover the measured local fabric.")
      .def_static(
          "create",
          [](const HardwareDefinition& definition) {
            return take(create_fabric(definition));
          },
          py::arg("definition"),
          py::call_guard<py::gil_scoped_release>(),
          "Create a fabric from measured capacity plus an artificial "
          "hardware definition.")
      .def_static(
          "create_from_json",
          [](const std::string& text) {
            auto definition = take(parse_hardware_definition(text));
            return take(create_fabric(definition));
          },
          py::arg("text"),
          py::call_guard<py::gil_scoped_release>(),
          "Parse an avant.hardware/v1 document and create the fabric.")
      .def_readonly("schema", &FabricReport::schema)
      .def_readonly("generated_at", &FabricReport::generated_at)
      .def_readonly("os", &FabricReport::os)
      .def_readonly("architecture", &FabricReport::architecture)
      .def_property_readonly(
          "cpu", [](const FabricReport& report) { return report.cpu; })
      .def_readonly("compute_pools", &FabricReport::compute_pools)
      .def_readonly("memory_pools", &FabricReport::memory_pools)
      .def_readonly("framework_adapters", &FabricReport::framework_adapters)
      .def_readonly("workloads", &FabricReport::workloads)
      .def_readonly("definition_schema", &FabricReport::definition_schema)
      .def_readonly("distributed_execution",
                    &FabricReport::distributed_execution)
      .def_readonly("reservations", &FabricReport::reservations)
      .def_readonly("cancellation", &FabricReport::cancellation)
      .def_readonly("telemetry", &FabricReport::telemetry)
      .def_readonly("limitations", &FabricReport::limitations)
      .def("to_json", [](const FabricReport& report) {
        return to_json(report);
      })
      .def("__repr__", [](const FabricReport& report) {
        return "Fabric(os='" + report.os + "', architecture='" +
               report.architecture + "', compute_pools=" +
               std::to_string(report.compute_pools.size()) +
               ", memory_pools=" + std::to_string(report.memory_pools.size()) +
               ")";
      });

  py::class_<ArtificialPoolSpec>(module, "ArtificialPoolSpec",
                                 "One artificial hardware pool declaration.")
      .def(py::init([](std::string id, std::string kind, std::string source,
                       std::string parent, std::uint64_t units,
                       std::uint64_t bytes, std::string detail) {
             ArtificialPoolSpec spec;
             spec.id = std::move(id);
             spec.kind = std::move(kind);
             spec.source = std::move(source);
             spec.parent = std::move(parent);
             spec.units = units;
             spec.bytes = bytes;
             spec.detail = std::move(detail);
             return spec;
           }),
           py::arg("id"), py::arg("kind"), py::arg("source") = "",
           py::arg("parent") = "", py::arg("units") = 0,
           py::arg("bytes") = 0, py::arg("detail") = "")
      .def_readwrite("id", &ArtificialPoolSpec::id)
      .def_readwrite("kind", &ArtificialPoolSpec::kind)
      .def_readwrite("source", &ArtificialPoolSpec::source)
      .def_readwrite("parent", &ArtificialPoolSpec::parent)
      .def_readwrite("units", &ArtificialPoolSpec::units)
      .def_readwrite("bytes", &ArtificialPoolSpec::bytes)
      .def_readwrite("detail", &ArtificialPoolSpec::detail);

  py::class_<HardwareDefinition>(module, "HardwareDefinition",
                                 "An avant.hardware/v1 definition.")
      .def(py::init([](std::string schema) {
             HardwareDefinition definition;
             definition.schema = std::move(schema);
             return definition;
           }),
           py::arg("schema") = "avant.hardware/v1")
      .def_static(
          "from_json",
          [](const std::string& text) {
            return take(parse_hardware_definition(text));
          },
          py::arg("text"), "Parse an avant.hardware/v1 document.")
      .def_static(
          "load",
          [](const std::string& path) {
            return take(parse_hardware_definition(read_text_file(path)));
          },
          py::arg("path"), "Read and parse an avant.hardware/v1 file.")
      .def_readwrite("schema", &HardwareDefinition::schema)
      .def_readonly("pools", &HardwareDefinition::pools)
      .def("add_pool",
           [](HardwareDefinition& self, const ArtificialPoolSpec& pool)
               -> HardwareDefinition& {
             self.pools.push_back(pool);
             return self;
           },
           py::arg("pool"), py::return_value_policy::reference_internal)
      .def("__repr__", [](const HardwareDefinition& definition) {
        return "HardwareDefinition(schema='" + definition.schema +
               "', pools=" + std::to_string(definition.pools.size()) + ")";
      });
}

}  // namespace avant::python
