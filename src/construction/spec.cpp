// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/construction/construction.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avant/core/json.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

constexpr double kUint64ExclusiveLimit = 18446744073709551616.0;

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

Result<std::uint64_t> optional_uint(const json::Value& object,
                                    std::string_view name,
                                    std::uint64_t fallback) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return fallback;
  }
  if (!value->is_number() || value->number < 0.0 ||
      std::floor(value->number) != value->number ||
      value->number >= kUint64ExclusiveLimit) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) +
                      "' must be a non-negative integer");
  }
  return static_cast<std::uint64_t>(value->number);
}

Result<unsigned> optional_unsigned(const json::Value& object,
                                   std::string_view name,
                                   unsigned fallback) {
  auto value = optional_uint(object, name, fallback);
  if (!value.ok()) {
    return value.status();
  }
  if (value.value() > std::numeric_limits<unsigned>::max()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' is too large");
  }
  return static_cast<unsigned>(value.value());
}

Result<bool> optional_bool(const json::Value& object, std::string_view name,
                           bool fallback) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return fallback;
  }
  if (!value->is_boolean()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be a boolean");
  }
  return value->boolean;
}

Result<std::vector<std::string>> optional_string_array(
    const json::Value& object, std::string_view name,
    std::vector<std::string> fallback) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return fallback;
  }
  if (!value->is_array()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be an array");
  }
  std::vector<std::string> result;
  for (const auto& item : value->array) {
    if (!item.is_string() || item.string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "field '" + std::string(name) +
                        "' must contain non-empty strings");
    }
    result.push_back(item.string);
  }
  return result;
}

Result<ProcessingUnitKind> parse_unit_kind(std::string_view value) {
  if (value == "general") {
    return ProcessingUnitKind::general;
  }
  if (value == "matrix") {
    return ProcessingUnitKind::matrix;
  }
  if (value == "tensor") {
    return ProcessingUnitKind::tensor;
  }
  if (value == "vector") {
    return ProcessingUnitKind::vector;
  }
  if (value == "parallel") {
    return ProcessingUnitKind::parallel;
  }
  if (value == "reduction") {
    return ProcessingUnitKind::reduction;
  }
  if (value == "transform") {
    return ProcessingUnitKind::transform;
  }
  if (value == "specialized") {
    return ProcessingUnitKind::specialized;
  }
  return Status(StatusCode::invalid_argument,
                "unknown processing unit kind '" + std::string(value) + "'");
}

bool known_memory_domain(std::string_view domain) {
  return domain == "host_ram" || domain == "tensor_memory" ||
         domain == "shared_memory" || domain == "pinned_host" ||
         domain == "device_memory" || domain == "unified_memory" ||
         domain == "peer_memory" || domain == "remote_memory";
}

Status add_component_id(std::vector<std::string>& ids,
                        const std::string& id) {
  if (std::find(ids.begin(), ids.end(), id) != ids.end()) {
    return Status(StatusCode::invalid_argument,
                  "duplicate architecture component id '" + id + "'");
  }
  ids.push_back(id);
  return Status::Ok();
}

}  // namespace

const char* processing_unit_kind_name(ProcessingUnitKind kind) noexcept {
  switch (kind) {
    case ProcessingUnitKind::general:
      return "general";
    case ProcessingUnitKind::matrix:
      return "matrix";
    case ProcessingUnitKind::tensor:
      return "tensor";
    case ProcessingUnitKind::vector:
      return "vector";
    case ProcessingUnitKind::parallel:
      return "parallel";
    case ProcessingUnitKind::reduction:
      return "reduction";
    case ProcessingUnitKind::transform:
      return "transform";
    case ProcessingUnitKind::specialized:
      return "specialized";
  }
  return "unknown";
}

Result<ArchitectureSpec> parse_architecture(std::string_view text) {
  auto document = json::parse(text);
  if (!document.ok()) {
    return document.status();
  }
  if (!document.value().is_object()) {
    return Status(StatusCode::invalid_argument,
                  "architecture document must be a JSON object");
  }
  const auto& root = document.value();
  const json::Value* schema = root.find("schema");
  if (schema == nullptr || !schema->is_string() ||
      schema->string != kArchitectureSchema) {
    return Status(StatusCode::invalid_argument,
                  "architecture schema must be '" +
                      std::string(kArchitectureSchema) + "'");
  }

  ArchitectureSpec spec;
  spec.schema = std::string(kArchitectureSchema);
  auto id = required_string(root, "id");
  if (!id.ok()) {
    return id.status();
  }
  spec.id = id.value();
  auto kind = optional_string(root, "kind", "cpu");
  if (!kind.ok()) {
    return kind.status();
  }
  if (kind.value() != "cpu" && kind.value() != "gpu" &&
      kind.value() != "software_gpu" && kind.value() != "heterogeneous" &&
      kind.value() != "artificial") {
    return Status(StatusCode::invalid_argument,
                  "architecture kind must be cpu, gpu, software_gpu, "
                  "heterogeneous or artificial");
  }
  spec.kind = kind.value();
  auto provenance = optional_string(
      root, "provenance", spec.kind == "software_gpu" ? "software" : "physical");
  if (!provenance.ok()) {
    return provenance.status();
  }
  spec.provenance = provenance.value();
  auto workload = optional_string(root, "workload", "general");
  if (!workload.ok()) {
    return workload.status();
  }
  spec.workload = workload.value();
  auto backend = optional_string(root, "backend", "cpu-matmul");
  if (!backend.ok()) {
    return backend.status();
  }
  spec.backend_id = backend.value();

  const json::Value* units = root.find("processing_units");
  if (units == nullptr || !units->is_array() || units->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "architecture requires a non-empty 'processing_units' array");
  }
  std::vector<std::string> component_ids;
  for (const auto& item : units->array) {
    if (!item.is_object()) {
      return Status(StatusCode::invalid_argument,
                    "each processing unit must be an object");
    }
    ProcessingUnitSpec unit;
    auto unit_id = required_string(item, "id");
    if (!unit_id.ok()) {
      return unit_id.status();
    }
    unit.id = unit_id.value();
    auto duplicate = add_component_id(component_ids, unit.id);
    if (!duplicate.ok()) {
      return duplicate;
    }
    auto unit_kind = optional_string(item, "kind", "matrix");
    if (!unit_kind.ok()) {
      return unit_kind.status();
    }
    auto parsed_kind = parse_unit_kind(unit_kind.value());
    if (!parsed_kind.ok()) {
      return parsed_kind.status();
    }
    unit.kind = parsed_kind.value();
    auto count = optional_unsigned(item, "count", 1);
    if (!count.ok()) {
      return count.status();
    }
    if (count.value() == 0) {
      return Status(StatusCode::invalid_argument,
                    "processing unit '" + unit.id +
                        "' count must be greater than zero");
    }
    unit.count = count.value();
    auto logical_units = optional_uint(item, "logical_units", 1);
    if (!logical_units.ok()) {
      return logical_units.status();
    }
    if (logical_units.value() == 0) {
      return Status(StatusCode::invalid_argument,
                    "processing unit '" + unit.id +
                        "' logical_units must be greater than zero");
    }
    unit.logical_units = logical_units.value();
    auto threads = optional_unsigned(item, "threads", 1);
    if (!threads.ok()) {
      return threads.status();
    }
    if (threads.value() == 0) {
      return Status(StatusCode::invalid_argument,
                    "processing unit '" + unit.id +
                        "' threads must be greater than zero");
    }
    unit.threads = threads.value();
    auto operations = optional_string_array(item, "operations", {"matmul"});
    if (!operations.ok()) {
      return operations.status();
    }
    if (operations.value().empty()) {
      return Status(StatusCode::invalid_argument,
                    "processing unit '" + unit.id +
                        "' requires at least one operation");
    }
    unit.operations = std::move(operations.value());
    auto dtypes = optional_string_array(item, "dtypes", {"uint64"});
    if (!dtypes.ok()) {
      return dtypes.status();
    }
    if (dtypes.value().empty()) {
      return Status(StatusCode::invalid_argument,
                    "processing unit '" + unit.id +
                        "' requires at least one dtype");
    }
    unit.dtypes = std::move(dtypes.value());
    auto execution = optional_string(item, "execution", "auto");
    if (!execution.ok()) {
      return execution.status();
    }
    unit.execution = execution.value();
    auto input_types = optional_string_array(item, "input_types", {"tensor"});
    if (!input_types.ok()) {
      return input_types.status();
    }
    unit.input_types = std::move(input_types.value());
    auto output_types = optional_string_array(item, "output_types", {"tensor"});
    if (!output_types.ok()) {
      return output_types.status();
    }
    unit.output_types = std::move(output_types.value());
    auto parallelism = optional_string(item, "parallelism", "data");
    if (!parallelism.ok()) {
      return parallelism.status();
    }
    unit.parallelism = parallelism.value();
    auto memory_bytes = optional_uint(item, "memory_bytes", 0);
    if (!memory_bytes.ok()) {
      return memory_bytes.status();
    }
    if (item.find("memory_requirement_bytes") != nullptr) {
      auto requirement = optional_uint(item, "memory_requirement_bytes", 0);
      if (!requirement.ok()) {
        return requirement.status();
      }
      memory_bytes = requirement;
    }
    unit.memory_bytes = memory_bytes.value();
    auto provenance = optional_string(item, "provenance", "declared");
    if (!provenance.ok()) {
      return provenance.status();
    }
    unit.provenance = provenance.value();
    auto measurement = optional_string(item, "measurement", "unmeasured");
    if (!measurement.ok()) {
      return measurement.status();
    }
    unit.measurement = measurement.value();
    spec.processing_units.push_back(std::move(unit));
  }

  const json::Value* memory_spaces = root.find("memory_spaces");
  if (memory_spaces == nullptr || !memory_spaces->is_array() ||
      memory_spaces->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "architecture requires a non-empty 'memory_spaces' array");
  }
  for (const auto& item : memory_spaces->array) {
    if (!item.is_object()) {
      return Status(StatusCode::invalid_argument,
                    "each memory space must be an object");
    }
    MemorySpaceSpec space;
    auto space_id = required_string(item, "id");
    if (!space_id.ok()) {
      return space_id.status();
    }
    space.id = space_id.value();
    auto duplicate = add_component_id(component_ids, space.id);
    if (!duplicate.ok()) {
      return duplicate;
    }
    auto domain = optional_string(item, "domain", "host_ram");
    if (!domain.ok()) {
      return domain.status();
    }
    if (!known_memory_domain(domain.value())) {
      return Status(StatusCode::invalid_argument,
                    "unknown memory domain '" + domain.value() + "'");
    }
    space.domain = domain.value();
    auto bytes = optional_uint(item, "bytes", 0);
    if (!bytes.ok()) {
      return bytes.status();
    }
    if (bytes.value() == 0) {
      return Status(StatusCode::invalid_argument,
                    "memory space '" + space.id +
                        "' requires positive bytes");
    }
    space.bytes = bytes.value();
    auto alignment = optional_unsigned(item, "alignment", 64);
    if (!alignment.ok()) {
      return alignment.status();
    }
    if (alignment.value() == 0 || (alignment.value() & (alignment.value() - 1)) != 0 ||
        alignment.value() > 4096) {
      return Status(StatusCode::invalid_argument,
                    "memory space '" + space.id +
                        "' alignment must be a power of two up to 4096");
    }
    space.alignment = alignment.value();
    auto local = optional_bool(item, "local", true);
    if (!local.ok()) {
      return local.status();
    }
    space.local = local.value();
    auto owner = optional_string(item, "owner", spec.id);
    if (!owner.ok()) {
      return owner.status();
    }
    space.owner = owner.value();
    auto backing = optional_string(item, "backing", "host");
    if (!backing.ok()) {
      return backing.status();
    }
    space.backing = backing.value();
    auto controller = optional_string(item, "controller", "");
    if (!controller.ok()) {
      return controller.status();
    }
    space.controller = controller.value();
    auto provenance = optional_string(item, "provenance", "declared");
    if (!provenance.ok()) {
      return provenance.status();
    }
    space.provenance = provenance.value();
    auto measured = optional_bool(item, "measured", false);
    if (!measured.ok()) {
      return measured.status();
    }
    space.measured = measured.value();
    spec.memory_spaces.push_back(std::move(space));
  }

  const json::Value* interconnects = root.find("interconnects");
  if (interconnects == nullptr || !interconnects->is_array() ||
      interconnects->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "architecture requires a non-empty 'interconnects' array");
  }
  for (const auto& item : interconnects->array) {
    if (!item.is_object()) {
      return Status(StatusCode::invalid_argument,
                    "each interconnect must be an object");
    }
    InterconnectSpec link;
    auto link_id = required_string(item, "id");
    if (!link_id.ok()) {
      return link_id.status();
    }
    link.id = link_id.value();
    auto duplicate = add_component_id(component_ids, link.id);
    if (!duplicate.ok()) {
      return duplicate;
    }
    auto from = required_string(item, "from");
    if (!from.ok()) {
      return from.status();
    }
    link.from = from.value();
    auto to = required_string(item, "to");
    if (!to.ok()) {
      return to.status();
    }
    link.to = to.value();
    auto mechanism = optional_string(item, "mechanism", "host_memcpy");
    if (!mechanism.ok()) {
      return mechanism.status();
    }
    link.mechanism = mechanism.value();
    auto synchronization = optional_string(item, "synchronization", "synchronous");
    if (!synchronization.ok()) {
      return synchronization.status();
    }
    link.synchronization = synchronization.value();
    auto local = optional_bool(item, "local", true);
    if (!local.ok()) {
      return local.status();
    }
    link.local = local.value();
    auto bandwidth = optional_uint(item, "bandwidth_bytes_per_second", 0);
    if (!bandwidth.ok()) {
      return bandwidth.status();
    }
    link.bandwidth_bytes_per_second = bandwidth.value();
    auto latency = optional_uint(item, "latency_ns", 0);
    if (!latency.ok()) {
      return latency.status();
    }
    link.latency_ns = latency.value();
    auto measured = optional_bool(item, "measured", false);
    if (!measured.ok()) {
      return measured.status();
    }
    link.measured = measured.value();
    spec.interconnects.push_back(std::move(link));
  }

  const json::Value* queues = root.find("queues");
  if (queues == nullptr || !queues->is_array() || queues->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "architecture requires a non-empty 'queues' array");
  }
  for (const auto& item : queues->array) {
    if (!item.is_object()) {
      return Status(StatusCode::invalid_argument,
                    "each execution queue must be an object");
    }
    ExecutionQueueSpec queue;
    auto queue_id = required_string(item, "id");
    if (!queue_id.ok()) {
      return queue_id.status();
    }
    queue.id = queue_id.value();
    auto duplicate = add_component_id(component_ids, queue.id);
    if (!duplicate.ok()) {
      return duplicate;
    }
    auto depth = optional_unsigned(item, "depth", 1);
    if (!depth.ok()) {
      return depth.status();
    }
    if (depth.value() == 0) {
      return Status(StatusCode::invalid_argument,
                    "queue '" + queue.id +
                        "' depth must be greater than zero");
    }
    queue.depth = depth.value();
    auto policy = optional_string(item, "policy", "fifo");
    if (!policy.ok()) {
      return policy.status();
    }
    queue.policy = policy.value();
    spec.queues.push_back(std::move(queue));
  }

  if (const json::Value* scheduling = root.find("scheduling");
      scheduling != nullptr) {
    if (!scheduling->is_object()) {
      return Status(StatusCode::invalid_argument,
                    "field 'scheduling' must be an object");
    }
    auto policy = optional_string(*scheduling, "policy", "fifo");
    if (!policy.ok()) {
      return policy.status();
    }
    spec.scheduling_policy = policy.value();
    auto isolation = optional_string(*scheduling, "isolation", "process-local");
    if (!isolation.ok()) {
      return isolation.status();
    }
    spec.isolation = isolation.value();
  }

  return spec;
}

namespace {

std::string quote_array(const std::vector<std::string>& values) {
  std::string result = "[";
  for (std::size_t index = 0; index < values.size(); ++index) {
    if (index != 0) {
      result += ", ";
    }
    result += json::quote(values[index]);
  }
  result += "]";
  return result;
}

const char* boolean_name(bool value) noexcept { return value ? "true" : "false"; }

}  // namespace

std::string to_json(const ArchitectureSpec& spec) {
  std::ostringstream output;
  output << "{\n";
  output << "  \"schema\": " << json::quote(kArchitectureSchema) << ",\n";
  output << "  \"id\": " << json::quote(spec.id) << ",\n";
  output << "  \"kind\": " << json::quote(spec.kind) << ",\n";
  output << "  \"provenance\": " << json::quote(spec.provenance) << ",\n";
  output << "  \"workload\": " << json::quote(spec.workload) << ",\n";
  output << "  \"backend\": " << json::quote(spec.backend_id) << ",\n";
  output << "  \"processing_units\": [\n";
  for (std::size_t index = 0; index < spec.processing_units.size(); ++index) {
    const auto& unit = spec.processing_units[index];
    output << "    {\n";
    output << "      \"id\": " << json::quote(unit.id) << ",\n";
    output << "      \"kind\": "
           << json::quote(processing_unit_kind_name(unit.kind)) << ",\n";
    output << "      \"count\": " << unit.count << ",\n";
    output << "      \"logical_units\": " << unit.logical_units << ",\n";
    output << "      \"threads\": " << unit.threads << ",\n";
    output << "      \"operations\": " << quote_array(unit.operations)
           << ",\n";
    output << "      \"dtypes\": " << quote_array(unit.dtypes) << ",\n";
    output << "      \"input_types\": " << quote_array(unit.input_types)
           << ",\n";
    output << "      \"output_types\": " << quote_array(unit.output_types)
           << ",\n";
    output << "      \"execution\": " << json::quote(unit.execution) << ",\n";
    output << "      \"parallelism\": " << json::quote(unit.parallelism)
           << ",\n";
    output << "      \"memory_bytes\": " << unit.memory_bytes << ",\n";
    output << "      \"provenance\": " << json::quote(unit.provenance) << ",\n";
    output << "      \"measurement\": " << json::quote(unit.measurement)
           << "\n";
    output << "    }" << (index + 1 == spec.processing_units.size() ? "\n" : ",\n");
  }
  output << "  ],\n";
  output << "  \"memory_spaces\": [\n";
  for (std::size_t index = 0; index < spec.memory_spaces.size(); ++index) {
    const auto& space = spec.memory_spaces[index];
    output << "    {\n";
    output << "      \"id\": " << json::quote(space.id) << ",\n";
    output << "      \"domain\": " << json::quote(space.domain) << ",\n";
    output << "      \"backing\": " << json::quote(space.backing) << ",\n";
    output << "      \"bytes\": " << space.bytes << ",\n";
    output << "      \"alignment\": " << space.alignment << ",\n";
    output << "      \"local\": " << boolean_name(space.local) << ",\n";
    if (!space.owner.empty()) {
      output << "      \"owner\": " << json::quote(space.owner) << ",\n";
    }
    if (!space.controller.empty()) {
      output << "      \"controller\": " << json::quote(space.controller)
             << ",\n";
    }
    output << "      \"provenance\": " << json::quote(space.provenance)
           << ",\n";
    output << "      \"measured\": " << boolean_name(space.measured) << "\n";
    output << "    }" << (index + 1 == spec.memory_spaces.size() ? "\n" : ",\n");
  }
  output << "  ],\n";
  output << "  \"interconnects\": [\n";
  for (std::size_t index = 0; index < spec.interconnects.size(); ++index) {
    const auto& link = spec.interconnects[index];
    output << "    {\n";
    output << "      \"id\": " << json::quote(link.id) << ",\n";
    output << "      \"from\": " << json::quote(link.from) << ",\n";
    output << "      \"to\": " << json::quote(link.to) << ",\n";
    output << "      \"mechanism\": " << json::quote(link.mechanism) << ",\n";
    output << "      \"synchronization\": " << json::quote(link.synchronization)
           << ",\n";
    output << "      \"local\": " << boolean_name(link.local) << ",\n";
    output << "      \"bandwidth_bytes_per_second\": "
           << link.bandwidth_bytes_per_second << ",\n";
    output << "      \"latency_ns\": " << link.latency_ns << ",\n";
    output << "      \"measured\": " << boolean_name(link.measured) << "\n";
    output << "    }" << (index + 1 == spec.interconnects.size() ? "\n" : ",\n");
  }
  output << "  ],\n";
  output << "  \"queues\": [\n";
  for (std::size_t index = 0; index < spec.queues.size(); ++index) {
    const auto& queue = spec.queues[index];
    output << "    {\"id\": " << json::quote(queue.id)
           << ", \"depth\": " << queue.depth
           << ", \"policy\": " << json::quote(queue.policy) << "}"
           << (index + 1 == spec.queues.size() ? "\n" : ",\n");
  }
  output << "  ],\n";
  output << "  \"scheduling\": {\"policy\": "
         << json::quote(spec.scheduling_policy)
         << ", \"isolation\": " << json::quote(spec.isolation) << "}\n";
  output << "}";
  return output.str();
}

}  // namespace avant
