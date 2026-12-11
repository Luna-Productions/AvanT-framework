// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/fabric/fabric.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/scheduler/registry.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

std::string os_name() {
#if defined(__ANDROID__)
  return "android";
#elif defined(__linux__)
  return "linux";
#elif defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "macos";
#else
  return "unknown";
#endif
}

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

Result<std::uint64_t> optional_unsigned_member(const json::Value& object,
                                               std::string_view name,
                                               bool& present) {
  present = false;
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return std::uint64_t{0};
  }
  present = true;
  if (!value->is_number()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be a number");
  }
  constexpr double kUint64ExclusiveLimit = 18446744073709551616.0;
  if (value->number < 0.0 || std::floor(value->number) != value->number ||
      value->number >= kUint64ExclusiveLimit) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) +
                      "' must be a non-negative integer");
  }
  return static_cast<std::uint64_t>(value->number);
}

Result<std::string> optional_string_member(const json::Value& object,
                                           std::string_view name,
                                           bool& present) {
  present = false;
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return std::string{};
  }
  present = true;
  if (!value->is_string()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be a string");
  }
  return value->string;
}

const ComputePool* find_compute_pool(const FabricReport& report,
                                     std::string_view id) {
  for (const auto& pool : report.compute_pools) {
    if (pool.id == id) {
      return &pool;
    }
  }
  return nullptr;
}

const MemoryPool* find_memory_pool(const FabricReport& report,
                                   std::string_view id) {
  for (const auto& pool : report.memory_pools) {
    if (pool.id == id) {
      return &pool;
    }
  }
  return nullptr;
}

bool pool_id_exists(const FabricReport& report, std::string_view id) {
  return find_compute_pool(report, id) != nullptr ||
         find_memory_pool(report, id) != nullptr;
}

std::string memory_domain_for_kind(std::string_view kind) {
  if (kind == "device_memory") {
    return "device_memory";
  }
  if (kind == "pinned_memory") {
    return "pinned_host";
  }
  if (kind == "unified_memory") {
    return "unified_memory";
  }
  if (kind == "peer_memory") {
    return "peer_memory";
  }
  return {};
}

}  // namespace

Result<HardwareDefinition> parse_hardware_definition(std::string_view text) {
  auto document = json::parse(text);
  if (!document.ok()) {
    return document.status();
  }
  if (!document.value().is_object()) {
    return Status(StatusCode::invalid_argument,
                  "hardware definition must be a JSON object");
  }
  const auto& root = document.value();
  const json::Value* schema = root.find("schema");
  if (schema == nullptr || !schema->is_string() ||
      schema->string != kHardwareDefinitionSchema) {
    return Status(StatusCode::invalid_argument,
                  "hardware definition schema must be '" +
                      std::string(kHardwareDefinitionSchema) + "'");
  }
  const json::Value* pools = root.find("pools");
  if (pools == nullptr || !pools->is_array()) {
    return Status(StatusCode::invalid_argument,
                  "hardware definition requires a 'pools' array");
  }
  if (pools->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "hardware definition must contain at least one pool");
  }

  HardwareDefinition definition;
  definition.schema = schema->string;
  for (const auto& element : pools->array) {
    if (!element.is_object()) {
      return Status(StatusCode::invalid_argument,
                    "every hardware pool must be an object");
    }
    const auto* id = element.find("id");
    const auto* kind = element.find("kind");
    if (id == nullptr || !id->is_string() || id->string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "every hardware pool requires a non-empty 'id'");
    }
    if (kind == nullptr || !kind->is_string() || kind->string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "hardware pool '" + id->string +
                        "' requires a non-empty 'kind'");
    }
    for (const auto& existing : definition.pools) {
      if (existing.id == id->string) {
        return Status(StatusCode::invalid_argument,
                      "duplicate hardware pool id '" + id->string + "'");
      }
    }

    bool has_source = false;
    auto source = optional_string_member(element, "source", has_source);
    if (!source.ok()) {
      return source.status();
    }
    bool has_parent = false;
    auto parent = optional_string_member(element, "parent", has_parent);
    if (!parent.ok()) {
      return parent.status();
    }
    bool has_units = false;
    auto units = optional_unsigned_member(element, "units", has_units);
    if (!units.ok()) {
      return units.status();
    }
    bool has_bytes = false;
    auto bytes = optional_unsigned_member(element, "bytes", has_bytes);
    if (!bytes.ok()) {
      return bytes.status();
    }
    bool has_detail = false;
    auto detail = optional_string_member(element, "detail", has_detail);
    if (!detail.ok()) {
      return detail.status();
    }
    if (has_source && source.value().empty()) {
      return Status(StatusCode::invalid_argument,
                    "hardware pool '" + id->string +
                        "' has an empty 'source'");
    }
    if (has_parent && parent.value().empty()) {
      return Status(StatusCode::invalid_argument,
                    "hardware pool '" + id->string +
                        "' has an empty 'parent'");
    }

    definition.pools.push_back(
        {id->string, kind->string, source.value(), parent.value(),
         units.value(), bytes.value(), detail.value()});
  }
  return definition;
}

Result<FabricReport> discover_fabric() {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }

  FabricReport report;
  report.schema = std::string(kFabricSchema);
  report.generated_at = utc_now_iso8601();
  report.os = os_name();
  report.architecture = cpu.value().architecture;
  report.cpu = cpu.value();
  for (const auto& workload : workloads()) {
    report.workloads.push_back(workload.id);
  }
  report.telemetry = "process-local";
  const double reported_cores =
      report.cpu.effective_cores > 0.0 || report.cpu.cpu_quota_limited
          ? report.cpu.effective_cores
          : static_cast<double>(report.cpu.logical_cores);
  const double effective_cores =
      std::isfinite(reported_cores) ? reported_cores : 0.0;
  const std::uint64_t effective_units =
      effective_cores > 0.0
          ? static_cast<std::uint64_t>(
                std::max(1.0, std::floor(effective_cores)))
          : 0;
  report.compute_pools = {
      {
          .id = "cpu-ai",
          .kind = "ai-compute",
          .unit = "worker-thread",
          .backend = "cpu-matmul",
          .source = "physical",
          .physical_source = "cpu",
          .total_units = report.cpu.logical_cores,
          .available_units = effective_units,
          .effective_units = effective_cores,
          .declared_units = 0,
          .capacity_source = report.cpu.cpu_limit_source,
          .parent_id = "",
          .artificial = false,
          .available = effective_cores > 0.0,
          .workloads = {"cpu-matmul"},
          .framework_adapters = {"native-library"},
          .detail =
              "Logical AI compute over measured host CPU. One unit is one "
              "worker thread; available units reflect the effective "
              "process/container quota. This is not a GPU or an accelerator "
              "claim.",
      },
      {
          .id = "accelerator-ai",
          .kind = "ai-compute",
          .unit = "accelerator",
          .backend = "",
          .source = "physical",
          .physical_source = "accelerator",
          .total_units = 0,
          .available_units = 0,
          .effective_units = 0.0,
          .declared_units = 0,
          .capacity_source = "unavailable",
          .parent_id = "",
          .artificial = false,
          .available = false,
          .workloads = {},
          .framework_adapters = {},
          .detail =
              "No GPU or accelerator discovery and execution backend is "
              "compiled in this build. No accelerator capacity is reported.",
      },
  };
  const auto& memory = report.cpu.host_memory;
  report.memory_pools = {
      {
          .id = "host-ai-memory",
          .domain = "host_ram",
          .source = "physical",
          .total_bytes = memory.total_bytes,
          .available_bytes = memory.effective_available_bytes,
          .effective_total_bytes = memory.effective_total_bytes,
          .declared_bytes = 0,
          .limit_source = memory.limit_source,
          .parent_id = "",
          .artificial = false,
          .available = memory.available_known,
          .virtualized = false,
          .detail =
              "Logical AI memory requests draw from measured host RAM subject "
              "to effective process/container limits. This is host-backed "
              "memory, not device VRAM.",
      },
      {
          .id = "pinned-host-memory",
          .domain = "pinned_host",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .declared_bytes = 0,
          .limit_source = "unavailable",
          .parent_id = "",
          .artificial = false,
          .available = false,
          .virtualized = false,
          .detail =
              "Pinned host memory is not implemented. No page-locked "
              "allocation path or accounting is claimed.",
      },
      {
          .id = "device-ai-memory",
          .domain = "device_memory",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .declared_bytes = 0,
          .limit_source = "unavailable",
          .parent_id = "",
          .artificial = false,
          .available = false,
          .virtualized = false,
          .detail =
              "No accelerator device-memory backend is available. Device "
              "memory is not emulated with host RAM.",
      },
      {
          .id = "unified-ai-memory",
          .domain = "unified_memory",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .declared_bytes = 0,
          .limit_source = "unavailable",
          .parent_id = "",
          .artificial = false,
          .available = false,
          .virtualized = false,
          .detail =
              "Unified memory is not implemented. No unified allocator is "
              "claimed.",
      },
      {
          .id = "peer-ai-memory",
          .domain = "peer_memory",
          .source = "physical",
          .total_bytes = 0,
          .available_bytes = 0,
          .effective_total_bytes = 0,
          .declared_bytes = 0,
          .limit_source = "unavailable",
          .parent_id = "",
          .artificial = false,
          .available = false,
          .virtualized = false,
          .detail =
              "Peer memory is not implemented. No peer allocator is claimed.",
      },
  };
  report.framework_adapters.clear();
  for (const auto& adapter : framework_adapters()) {
    report.framework_adapters.push_back(
        {adapter.id, adapter.status, adapter.detail});
  }
  report.reservations = true;
  report.cancellation = true;
  report.limitations = {
      "Logical pools are scheduling and accounting views over measured "
      "physical capacity; they do not create CPUs, GPUs, RAM or VRAM.",
      "Host RAM is not device memory and is never reported as VRAM.",
      "Capacity values are snapshots. The reservation implementation is "
      "process-local and is not a machine-wide or distributed lease.",
      "Pinned, unified and peer memory domains remain unavailable.",
      "Distributed execution, network transport and multi-node collectives "
      "are not implemented.",
      "No CUDA, ROCm, Vulkan, PyTorch or other framework compatibility is "
      "claimed by this report.",
  };
  return report;
}

Result<FabricReport> create_fabric(const HardwareDefinition& definition) {
  if (definition.schema != kHardwareDefinitionSchema) {
    return Status(StatusCode::invalid_argument,
                  "hardware definition schema must be '" +
                      std::string(kHardwareDefinitionSchema) + "'");
  }
  if (definition.pools.empty()) {
    return Status(StatusCode::invalid_argument,
                  "hardware definition must contain at least one pool");
  }

  auto discovered = discover_fabric();
  if (!discovered.ok()) {
    return discovered.status();
  }
  FabricReport report = std::move(discovered.value());

  std::optional<ComputePool> cpu_parent;
  if (const auto* pool = find_compute_pool(report, "cpu-ai")) {
    cpu_parent = *pool;
  }
  std::optional<MemoryPool> host_memory_parent;
  if (const auto* pool = find_memory_pool(report, "host-ai-memory")) {
    host_memory_parent = *pool;
  }

  std::uint64_t used_cpu_units = 0;
  std::uint64_t used_host_memory = 0;
  bool created_logical = false;
  bool created_simulated = false;
  for (const auto& spec : definition.pools) {
    if (spec.id.empty()) {
      return Status(StatusCode::invalid_argument,
                    "hardware pool id must not be empty");
    }
    if (pool_id_exists(report, spec.id)) {
      return Status(StatusCode::invalid_argument,
                    "hardware pool id '" + spec.id +
                        "' conflicts with an existing measured or created pool");
    }

    if (spec.kind == "cpu") {
      if (!spec.source.empty() && spec.source != "physical") {
        return Status(StatusCode::invalid_argument,
                      "CPU pool '" + spec.id +
                          "' must use source 'physical' because no CPU "
                          "virtualization backend is implemented");
      }
      if (!spec.parent.empty() && spec.parent != "cpu-ai") {
        return Status(StatusCode::invalid_argument,
                      "CPU pool '" + spec.id + "' parent must be 'cpu-ai'");
      }
      if (spec.units == 0 || spec.bytes != 0) {
        return Status(StatusCode::invalid_argument,
                      "CPU pool '" + spec.id +
                          "' requires positive 'units' and no 'bytes'");
      }
      if (!cpu_parent || !cpu_parent->available ||
          cpu_parent->available_units == 0) {
        return Status(StatusCode::resource_exhausted,
                      "measured cpu-ai capacity is unavailable");
      }
      if (spec.units > cpu_parent->available_units - used_cpu_units) {
        return Status(
            StatusCode::resource_exhausted,
            "CPU pool '" + spec.id +
                "' exceeds the remaining measured cpu-ai capacity of " +
                std::to_string(cpu_parent->available_units - used_cpu_units) +
                " worker-thread unit(s)");
      }
      used_cpu_units += spec.units;
      ComputePool pool;
      pool.id = spec.id;
      pool.kind = "ai-compute";
      pool.unit = "worker-thread";
      pool.backend = cpu_parent->backend;
      pool.source = "physical";
      pool.physical_source = "cpu-ai";
      pool.total_units = spec.units;
      pool.available_units = spec.units;
      pool.effective_units = static_cast<double>(spec.units);
      pool.capacity_source = cpu_parent->capacity_source;
      pool.parent_id = "cpu-ai";
      pool.artificial = true;
      pool.available = true;
      pool.workloads = cpu_parent->workloads;
      pool.framework_adapters = cpu_parent->framework_adapters;
      pool.detail = spec.detail.empty()
                        ? "Logical CPU slice over measured cpu-ai. It "
                          "partitions parent capacity and does not add CPU "
                          "capacity."
                        : spec.detail;
      report.compute_pools.push_back(std::move(pool));
      created_logical = true;
      continue;
    }

    if (spec.kind == "host_memory") {
      if (!spec.source.empty() && spec.source != "physical") {
        return Status(StatusCode::invalid_argument,
                      "host-memory pool '" + spec.id +
                          "' must use source 'physical'");
      }
      if (!spec.parent.empty() && spec.parent != "host-ai-memory") {
        return Status(StatusCode::invalid_argument,
                      "host-memory pool '" + spec.id +
                          "' parent must be 'host-ai-memory'");
      }
      if (spec.bytes == 0 || spec.units != 0) {
        return Status(StatusCode::invalid_argument,
                      "host-memory pool '" + spec.id +
                          "' requires positive 'bytes' and no 'units'");
      }
      if (!host_memory_parent || !host_memory_parent->available ||
          host_memory_parent->available_bytes == 0) {
        return Status(StatusCode::resource_exhausted,
                      "measured host-ai-memory capacity is unavailable");
      }
      if (spec.bytes >
          host_memory_parent->available_bytes - used_host_memory) {
        return Status(
            StatusCode::resource_exhausted,
            "host-memory pool '" + spec.id +
                "' exceeds the remaining measured host-ai-memory capacity of " +
                std::to_string(host_memory_parent->available_bytes -
                               used_host_memory) +
                " byte(s)");
      }
      used_host_memory += spec.bytes;
      MemoryPool pool;
      pool.id = spec.id;
      pool.domain = "host_ram";
      pool.source = "physical";
      pool.total_bytes = spec.bytes;
      pool.available_bytes = spec.bytes;
      pool.effective_total_bytes = spec.bytes;
      pool.limit_source = "parent:host-ai-memory";
      pool.parent_id = "host-ai-memory";
      pool.artificial = true;
      pool.available = true;
      pool.virtualized = false;
      pool.detail = spec.detail.empty()
                        ? "Logical host-memory slice over measured "
                          "host-ai-memory. It is host-backed and is not "
                          "device VRAM."
                        : spec.detail;
      report.memory_pools.push_back(std::move(pool));
      created_logical = true;
      continue;
    }

    if (spec.kind == "accelerator") {
      if (!spec.source.empty() && spec.source != "simulated") {
        return Status(StatusCode::invalid_argument,
                      "accelerator pool '" + spec.id +
                          "' must use source 'simulated'; no accelerator "
                          "backend is implemented");
      }
      if (!spec.parent.empty()) {
        return Status(StatusCode::invalid_argument,
                      "simulated accelerator pool '" + spec.id +
                          "' must not declare a parent");
      }
      if (spec.units == 0 || spec.bytes != 0) {
        return Status(StatusCode::invalid_argument,
                      "accelerator pool '" + spec.id +
                          "' requires positive 'units' and no 'bytes'");
      }
      ComputePool pool;
      pool.id = spec.id;
      pool.kind = "ai-compute";
      pool.unit = "accelerator";
      pool.source = "simulated";
      pool.physical_source = "none";
      pool.declared_units = spec.units;
      pool.capacity_source = "simulated";
      pool.artificial = true;
      pool.available = false;
      pool.detail = spec.detail.empty()
                        ? "Simulated accelerator hardware. Declared units are "
                          "for planning and tests only; the pool remains "
                          "unavailable and cannot satisfy a physical "
                          "accelerator request."
                        : spec.detail;
      report.compute_pools.push_back(std::move(pool));
      created_simulated = true;
      continue;
    }

    const std::string domain = memory_domain_for_kind(spec.kind);
    if (!domain.empty()) {
      if (!spec.source.empty() && spec.source != "simulated") {
        return Status(StatusCode::invalid_argument,
                      "simulated memory pool '" + spec.id +
                          "' must use source 'simulated'");
      }
      if (!spec.parent.empty()) {
        return Status(StatusCode::invalid_argument,
                      "simulated memory pool '" + spec.id +
                          "' must not declare a parent");
      }
      if (spec.bytes == 0 || spec.units != 0) {
        return Status(StatusCode::invalid_argument,
                      "memory pool '" + spec.id +
                          "' requires positive 'bytes' and no 'units'");
      }
      MemoryPool pool;
      pool.id = spec.id;
      pool.domain = domain;
      pool.source = "simulated";
      pool.declared_bytes = spec.bytes;
      pool.limit_source = "simulated";
      pool.artificial = true;
      pool.available = false;
      pool.virtualized = false;
      pool.detail = spec.detail.empty()
                        ? "Simulated " + domain +
                              " hardware. Declared bytes are for planning and "
                              "tests only; the pool remains unavailable and "
                              "cannot satisfy physical memory requests."
                        : spec.detail;
      report.memory_pools.push_back(std::move(pool));
      created_simulated = true;
      continue;
    }

    return Status(StatusCode::invalid_argument,
                  "hardware pool '" + spec.id + "' has unsupported kind '" +
                      spec.kind + "'");
  }

  if (used_cpu_units > 0) {
    for (auto& pool : report.compute_pools) {
      if (pool.id == "cpu-ai") {
        pool.available_units -= used_cpu_units;
        pool.effective_units =
            std::max(0.0, pool.effective_units -
                              static_cast<double>(used_cpu_units));
      }
    }
  }
  if (used_host_memory > 0) {
    for (auto& pool : report.memory_pools) {
      if (pool.id == "host-ai-memory") {
        pool.available_bytes -= used_host_memory;
      }
    }
  }
  report.definition_schema = definition.schema;
  if (created_logical) {
    report.limitations.push_back(
        "Created logical pools partition measured parent capacity and do not "
        "add CPUs or RAM. Their sum is bounded by the parent snapshot.");
  }
  if (created_simulated) {
    report.limitations.push_back(
        "Created simulated pools declare a shape for planning and tests. They "
        "remain unavailable and cannot satisfy physical requests.");
  }
  return report;
}

std::string to_json(const FabricReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(report.generated_at) << ",\n";
  out << "  \"definition\": ";
  if (report.definition_schema.empty()) {
    out << "null";
  } else {
    out << "{\n";
    out << "    \"schema\": " << json::quote(report.definition_schema)
        << ",\n";
    out << "    \"applied\": true\n";
    out << "  }";
  }
  out << ",\n";
  out << "  \"host\": {\n";
  out << "    \"os\": " << json::quote(report.os) << ",\n";
  out << "    \"architecture\": " << json::quote(report.architecture) << "\n";
  out << "  },\n";
  out << "  \"cpu\": {\n";
  out << "    \"logical_cores\": " << report.cpu.logical_cores << ",\n";
  out << "    \"affinity_cores\": " << report.cpu.affinity_cores << ",\n";
  out << "    \"effective_cpu_cores\": " << report.cpu.effective_cores << ",\n";
  out << "    \"cpu_limit_source\": "
      << json::quote(report.cpu.cpu_limit_source) << ",\n";
  out << "    \"host_memory\": {\n";
  out << "      \"total_bytes\": " << report.cpu.host_memory.total_bytes
      << ",\n";
  out << "      \"available_bytes\": "
      << report.cpu.host_memory.available_bytes << ",\n";
  out << "      \"effective_total_bytes\": "
      << report.cpu.host_memory.effective_total_bytes << ",\n";
  out << "      \"effective_available_bytes\": "
      << report.cpu.host_memory.effective_available_bytes << ",\n";
  out << "      \"limit_source\": "
      << json::quote(report.cpu.host_memory.limit_source) << "\n";
  out << "    }\n";
  out << "  },\n";
  out << "  \"compute_pools\": [\n";
  for (std::size_t index = 0; index < report.compute_pools.size(); ++index) {
    const auto& pool = report.compute_pools[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(pool.id) << ",\n";
    out << "      \"kind\": " << json::quote(pool.kind) << ",\n";
    out << "      \"unit\": " << json::quote(pool.unit) << ",\n";
    out << "      \"backend\": " << json::quote(pool.backend) << ",\n";
    out << "      \"source\": " << json::quote(pool.source) << ",\n";
    out << "      \"physical_source\": " << json::quote(pool.physical_source)
        << ",\n";
    out << "      \"total_units\": " << pool.total_units << ",\n";
    out << "      \"available_units\": " << pool.available_units << ",\n";
    out << "      \"effective_units\": " << pool.effective_units << ",\n";
    out << "      \"declared_units\": " << pool.declared_units << ",\n";
    out << "      \"capacity_source\": " << json::quote(pool.capacity_source)
        << ",\n";
    out << "      \"parent_id\": ";
    if (pool.parent_id.empty()) {
      out << "null";
    } else {
      out << json::quote(pool.parent_id);
    }
    out << ",\n";
    out << "      \"artificial\": " << (pool.artificial ? "true" : "false")
        << ",\n";
    out << "      \"available\": " << (pool.available ? "true" : "false")
        << ",\n";
    out << "      \"workloads\": ";
    write_strings(out, pool.workloads, "      ");
    out << ",\n";
    out << "      \"framework_adapters\": ";
    write_strings(out, pool.framework_adapters, "      ");
    out << ",\n";
    out << "      \"detail\": " << json::quote(pool.detail) << "\n";
    out << "    }" << (index + 1 == report.compute_pools.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"memory_pools\": [\n";
  for (std::size_t index = 0; index < report.memory_pools.size(); ++index) {
    const auto& pool = report.memory_pools[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(pool.id) << ",\n";
    out << "      \"domain\": " << json::quote(pool.domain) << ",\n";
    out << "      \"source\": " << json::quote(pool.source) << ",\n";
    out << "      \"total_bytes\": " << pool.total_bytes << ",\n";
    out << "      \"available_bytes\": " << pool.available_bytes << ",\n";
    out << "      \"effective_total_bytes\": " << pool.effective_total_bytes
        << ",\n";
    out << "      \"declared_bytes\": " << pool.declared_bytes << ",\n";
    out << "      \"limit_source\": " << json::quote(pool.limit_source)
        << ",\n";
    out << "      \"parent_id\": ";
    if (pool.parent_id.empty()) {
      out << "null";
    } else {
      out << json::quote(pool.parent_id);
    }
    out << ",\n";
    out << "      \"artificial\": " << (pool.artificial ? "true" : "false")
        << ",\n";
    out << "      \"available\": " << (pool.available ? "true" : "false")
        << ",\n";
    out << "      \"virtualized\": " << (pool.virtualized ? "true" : "false")
        << ",\n";
    out << "      \"detail\": " << json::quote(pool.detail) << "\n";
    out << "    }"
        << (index + 1 == report.memory_pools.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"framework_adapters\": [\n";
  for (std::size_t index = 0; index < report.framework_adapters.size();
       ++index) {
    const auto& adapter = report.framework_adapters[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(adapter.id) << ",\n";
    out << "      \"status\": " << json::quote(adapter.status) << ",\n";
    out << "      \"detail\": " << json::quote(adapter.detail) << "\n";
    out << "    }"
        << (index + 1 == report.framework_adapters.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"capabilities\": {\n";
  out << "    \"workloads\": ";
  write_strings(out, report.workloads, "    ");
  out << ",\n";
  out << "    \"distributed_execution\": "
      << (report.distributed_execution ? "true" : "false") << ",\n";
  out << "    \"reservations\": " << (report.reservations ? "true" : "false")
      << ",\n";
  out << "    \"reservation_scope\": \"process-local\",\n";
  out << "    \"cancellation\": " << (report.cancellation ? "true" : "false")
      << ",\n";
  out << "    \"telemetry\": " << json::quote(report.telemetry) << "\n";
  out << "  },\n";
  out << "  \"allocation\": {\n";
  out << "    \"reservation_supported\": true,\n";
  out << "    \"reservation_scope\": \"process-local\",\n";
  out << "    \"oversubscription\": false,\n";
  out << "    \"capacity_basis\": \"effective_snapshot\"\n";
  out << "  },\n";
  out << "  \"limitations\": " << json::array(report.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
