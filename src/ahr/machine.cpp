// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/ahr/machine.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/version.hpp"

namespace avant::ahr {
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
                                   std::string_view name, unsigned fallback) {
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

Result<const json::Value*> optional_object(const json::Value& object,
                                           std::string_view name) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return static_cast<const json::Value*>(nullptr);
  }
  if (!value->is_object()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be an object");
  }
  return value;
}

Result<const json::Value*> optional_array(const json::Value& object,
                                          std::string_view name) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return static_cast<const json::Value*>(nullptr);
  }
  if (!value->is_array()) {
    return Status(StatusCode::invalid_argument,
                  "field '" + std::string(name) + "' must be an array");
  }
  return value;
}

Result<CpuUnitSpec> parse_cpu_unit(const json::Value& object) {
  if (!object.is_object()) {
    return Status(StatusCode::invalid_argument,
                  "cpu.units entries must be objects");
  }
  CpuUnitSpec unit;
  auto id = required_string(object, "id");
  if (!id.ok()) {
    return id.status();
  }
  unit.id = id.value();
  auto kind = optional_string(object, "kind", unit.kind);
  if (!kind.ok()) {
    return kind.status();
  }
  unit.kind = kind.value();
  auto logical_units =
      optional_uint(object, "logical_units", unit.logical_units);
  if (!logical_units.ok()) {
    return logical_units.status();
  }
  if (logical_units.value() == 0) {
    return Status(StatusCode::invalid_argument,
                  "cpu unit '" + unit.id +
                      "' logical_units must be greater than zero");
  }
  unit.logical_units = logical_units.value();
  auto vcpus = optional_unsigned(object, "vcpus", unit.vcpus);
  if (!vcpus.ok()) {
    return vcpus.status();
  }
  unit.vcpus = vcpus.value();
  auto threads = optional_unsigned(object, "threads", unit.threads);
  if (!threads.ok()) {
    return threads.status();
  }
  unit.threads = threads.value();
  auto operations = optional_string_array(object, "operations",
                                          unit.operations);
  if (!operations.ok()) {
    return operations.status();
  }
  unit.operations = operations.value();
  auto dtypes = optional_string_array(object, "dtypes", unit.dtypes);
  if (!dtypes.ok()) {
    return dtypes.status();
  }
  unit.dtypes = dtypes.value();
  auto memory = optional_uint(object, "memory_bytes", unit.memory_bytes);
  if (!memory.ok()) {
    return memory.status();
  }
  unit.memory_bytes = memory.value();
  return unit;
}

Result<MemorySpaceSpec> parse_memory_space(const json::Value& object) {
  if (!object.is_object()) {
    return Status(StatusCode::invalid_argument,
                  "memory.spaces entries must be objects");
  }
  MemorySpaceSpec space;
  auto id = required_string(object, "id");
  if (!id.ok()) {
    return id.status();
  }
  space.id = id.value();
  auto domain = optional_string(object, "domain", space.domain);
  if (!domain.ok()) {
    return domain.status();
  }
  space.domain = domain.value();
  auto bytes = optional_uint(object, "bytes", 0);
  if (!bytes.ok()) {
    return bytes.status();
  }
  if (bytes.value() == 0) {
    return Status(StatusCode::invalid_argument,
                  "memory space '" + space.id + "' must declare bytes > 0");
  }
  space.bytes = bytes.value();
  auto alignment = optional_uint(object, "alignment", space.alignment);
  if (!alignment.ok()) {
    return alignment.status();
  }
  if (alignment.value() == 0 ||
      alignment.value() > std::numeric_limits<std::size_t>::max()) {
    return Status(StatusCode::invalid_argument,
                  "memory space '" + space.id +
                      "' alignment must be a positive size");
  }
  space.alignment = static_cast<std::size_t>(alignment.value());
  auto local = optional_bool(object, "local", space.local);
  if (!local.ok()) {
    return local.status();
  }
  space.local = local.value();
  auto provenance = optional_string(object, "provenance", space.provenance);
  if (!provenance.ok()) {
    return provenance.status();
  }
  space.provenance = provenance.value();
  if (space.provenance != "declared" && space.provenance != "software" &&
      space.provenance != "emulated") {
    return Status(StatusCode::invalid_argument,
                  "memory space '" + space.id +
                      "' provenance must be 'declared', 'software' or "
                      "'emulated'; artificial spaces are never measured");
  }
  return space;
}

Result<GpuSpec> parse_gpu(const json::Value& object) {
  GpuSpec gpu;
  auto enabled = optional_bool(object, "enabled", gpu.enabled);
  if (!enabled.ok()) {
    return enabled.status();
  }
  gpu.enabled = enabled.value();
  auto id = optional_string(object, "id", gpu.id);
  if (!id.ok()) {
    return id.status();
  }
  gpu.id = id.value();
  auto logical_units = optional_uint(object, "logical_units", gpu.logical_units);
  if (!logical_units.ok()) {
    return logical_units.status();
  }
  if (logical_units.value() == 0) {
    return Status(StatusCode::invalid_argument,
                  "gpu.logical_units must be greater than zero");
  }
  gpu.logical_units = logical_units.value();
  auto backend = optional_string(object, "backend", gpu.backend);
  if (!backend.ok()) {
    return backend.status();
  }
  gpu.backend = backend.value();
  auto vram = optional_uint(object, "vram_bytes", gpu.vram_bytes);
  if (!vram.ok()) {
    return vram.status();
  }
  gpu.vram_bytes = vram.value();
  auto units = optional_unsigned(object, "compute_units", gpu.compute_units);
  if (!units.ok()) {
    return units.status();
  }
  gpu.compute_units = units.value();
  auto threads = optional_unsigned(object, "threads", gpu.threads);
  if (!threads.ok()) {
    return threads.status();
  }
  gpu.threads = threads.value();
  auto operations = optional_string_array(object, "operations",
                                          gpu.operations);
  if (!operations.ok()) {
    return operations.status();
  }
  gpu.operations = operations.value();
  auto dtypes = optional_string_array(object, "dtypes", gpu.dtypes);
  if (!dtypes.ok()) {
    return dtypes.status();
  }
  gpu.dtypes = dtypes.value();
  return gpu;
}

Result<StorageSpec> parse_storage(const json::Value& object) {
  if (!object.is_object()) {
    return Status(StatusCode::invalid_argument,
                  "storage entries must be objects");
  }
  StorageSpec storage;
  auto id = required_string(object, "id");
  if (!id.ok()) {
    return id.status();
  }
  storage.id = id.value();
  auto kind = optional_string(object, "kind", storage.kind);
  if (!kind.ok()) {
    return kind.status();
  }
  storage.kind = kind.value();
  auto bytes = optional_uint(object, "bytes", storage.bytes);
  if (!bytes.ok()) {
    return bytes.status();
  }
  storage.bytes = bytes.value();
  auto backing = optional_string(object, "backing", storage.backing);
  if (!backing.ok()) {
    return backing.status();
  }
  storage.backing = backing.value();
  auto required = optional_bool(object, "required", storage.required);
  if (!required.ok()) {
    return required.status();
  }
  storage.required = required.value();
  auto provenance = optional_string(object, "provenance", storage.provenance);
  if (!provenance.ok()) {
    return provenance.status();
  }
  storage.provenance = provenance.value();
  return storage;
}

Result<InterconnectSpec> parse_interconnect(const json::Value& object) {
  if (!object.is_object()) {
    return Status(StatusCode::invalid_argument,
                  "interconnects entries must be objects");
  }
  InterconnectSpec link;
  auto id = required_string(object, "id");
  if (!id.ok()) {
    return id.status();
  }
  link.id = id.value();
  auto from = required_string(object, "from");
  if (!from.ok()) {
    return from.status();
  }
  link.from = from.value();
  auto to = required_string(object, "to");
  if (!to.ok()) {
    return to.status();
  }
  link.to = to.value();
  auto mechanism = optional_string(object, "mechanism", link.mechanism);
  if (!mechanism.ok()) {
    return mechanism.status();
  }
  link.mechanism = mechanism.value();
  auto sync = optional_string(object, "synchronization", link.synchronization);
  if (!sync.ok()) {
    return sync.status();
  }
  link.synchronization = sync.value();
  auto local = optional_bool(object, "local", link.local);
  if (!local.ok()) {
    return local.status();
  }
  link.local = local.value();
  return link;
}

Result<QueueSpec> parse_queue(const json::Value& object) {
  if (!object.is_object()) {
    return Status(StatusCode::invalid_argument,
                  "queues entries must be objects");
  }
  QueueSpec queue;
  auto id = required_string(object, "id");
  if (!id.ok()) {
    return id.status();
  }
  queue.id = id.value();
  auto depth = optional_unsigned(object, "depth", queue.depth);
  if (!depth.ok()) {
    return depth.status();
  }
  queue.depth = depth.value();
  auto policy = optional_string(object, "policy", queue.policy);
  if (!policy.ok()) {
    return policy.status();
  }
  queue.policy = policy.value();
  return queue;
}

Result<OvercommitPolicy> parse_overcommit(const json::Value& object) {
  OvercommitPolicy policy;
  auto mode = optional_string(object, "mode", "reject");
  if (!mode.ok()) {
    return mode.status();
  }
  if (mode.value() == "reject") {
    policy.mode = OvercommitMode::reject;
  } else if (mode.value() == "allow") {
    policy.mode = OvercommitMode::allow;
  } else {
    return Status(StatusCode::invalid_argument,
                  "overcommit.mode must be 'reject' or 'allow'");
  }
  const json::Value* ratio = object.find("max_ratio");
  if (ratio != nullptr) {
    if (!ratio->is_number() || !std::isfinite(ratio->number) ||
        ratio->number < 1.0) {
      return Status(StatusCode::invalid_argument,
                    "overcommit.max_ratio must be a number >= 1.0");
    }
    policy.max_ratio = ratio->number;
  }
  return policy;
}

void write_string_array(std::ostringstream& out,
                        const std::vector<std::string>& values) {
  out << json::array(values);
}

}  // namespace

const char* overcommit_mode_name(OvercommitMode mode) noexcept {
  switch (mode) {
    case OvercommitMode::allow:
      return "allow";
    case OvercommitMode::reject:
    default:
      return "reject";
  }
}

Result<MachineSpec> parse_machine_spec(std::string_view text) {
  auto parsed = json::parse(text);
  if (!parsed.ok()) {
    return parsed.status();
  }
  const json::Value& root = parsed.value();
  if (!root.is_object()) {
    return Status(StatusCode::invalid_argument,
                  "AHNR machine document must be a JSON object");
  }

  MachineSpec spec;
  auto schema = required_string(root, "schema");
  if (!schema.ok()) {
    return schema.status();
  }
  if (schema.value() != kAhrMachineSchema) {
    return Status(StatusCode::invalid_argument,
                  "AHNR machine schema must be '" +
                      std::string(kAhrMachineSchema) + "', got '" +
                      schema.value() + "'");
  }
  auto id = required_string(root, "id");
  if (!id.ok()) {
    return id.status();
  }
  spec.id = id.value();
  auto kind = optional_string(root, "kind", spec.kind);
  if (!kind.ok()) {
    return kind.status();
  }
  spec.kind = kind.value();
  auto backend = optional_string(root, "backend", spec.backend);
  if (!backend.ok()) {
    return backend.status();
  }
  spec.backend = backend.value();
  auto workload = optional_string(root, "workload", spec.workload);
  if (!workload.ok()) {
    return workload.status();
  }
  spec.workload = workload.value();

  auto scheduling = optional_object(root, "scheduling");
  if (!scheduling.ok()) {
    return scheduling.status();
  }
  if (scheduling.value() != nullptr) {
    auto policy = optional_string(*scheduling.value(), "policy",
                                  spec.scheduling_policy);
    if (!policy.ok()) {
      return policy.status();
    }
    spec.scheduling_policy = policy.value();
    auto isolation = optional_string(*scheduling.value(), "isolation",
                                     spec.isolation);
    if (!isolation.ok()) {
      return isolation.status();
    }
    spec.isolation = isolation.value();
  }

  auto overcommit = optional_object(root, "overcommit");
  if (!overcommit.ok()) {
    return overcommit.status();
  }
  if (overcommit.value() != nullptr) {
    auto policy = parse_overcommit(*overcommit.value());
    if (!policy.ok()) {
      return policy.status();
    }
    spec.overcommit = policy.value();
  }

  auto cpu = optional_object(root, "cpu");
  if (!cpu.ok()) {
    return cpu.status();
  }
  if (cpu.value() == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "field 'cpu' must be an object with a 'units' array");
  }
  auto units = optional_array(*cpu.value(), "units");
  if (!units.ok()) {
    return units.status();
  }
  if (units.value() == nullptr || units.value()->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "cpu.units must contain at least one processing unit");
  }
  for (const auto& item : units.value()->array) {
    auto unit = parse_cpu_unit(item);
    if (!unit.ok()) {
      return unit.status();
    }
    spec.cpu_units.push_back(std::move(unit.value()));
  }

  auto memory = optional_object(root, "memory");
  if (!memory.ok()) {
    return memory.status();
  }
  if (memory.value() == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "field 'memory' must be an object with a 'spaces' array");
  }
  auto spaces = optional_array(*memory.value(), "spaces");
  if (!spaces.ok()) {
    return spaces.status();
  }
  if (spaces.value() == nullptr || spaces.value()->array.empty()) {
    return Status(StatusCode::invalid_argument,
                  "memory.spaces must contain at least one memory space");
  }
  for (const auto& item : spaces.value()->array) {
    auto space = parse_memory_space(item);
    if (!space.ok()) {
      return space.status();
    }
    spec.memory_spaces.push_back(std::move(space.value()));
  }

  auto gpu = optional_object(root, "gpu");
  if (!gpu.ok()) {
    return gpu.status();
  }
  if (gpu.value() != nullptr) {
    auto parsed_gpu = parse_gpu(*gpu.value());
    if (!parsed_gpu.ok()) {
      return parsed_gpu.status();
    }
    spec.gpu = parsed_gpu.value();
  }

  auto storage = optional_array(root, "storage");
  if (!storage.ok()) {
    return storage.status();
  }
  if (storage.value() != nullptr) {
    for (const auto& item : storage.value()->array) {
      auto entry = parse_storage(item);
      if (!entry.ok()) {
        return entry.status();
      }
      spec.storage.push_back(std::move(entry.value()));
    }
  }

  auto interconnects = optional_array(root, "interconnects");
  if (!interconnects.ok()) {
    return interconnects.status();
  }
  if (interconnects.value() != nullptr) {
    for (const auto& item : interconnects.value()->array) {
      auto link = parse_interconnect(item);
      if (!link.ok()) {
        return link.status();
      }
      spec.interconnects.push_back(std::move(link.value()));
    }
  }

  auto queues = optional_array(root, "queues");
  if (!queues.ok()) {
    return queues.status();
  }
  if (queues.value() != nullptr) {
    for (const auto& item : queues.value()->array) {
      auto queue = parse_queue(item);
      if (!queue.ok()) {
        return queue.status();
      }
      spec.queues.push_back(std::move(queue.value()));
    }
  }

  return spec;
}

std::string to_json(const MachineSpec& spec) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(spec.schema) << ",\n";
  out << "  \"id\": " << json::quote(spec.id) << ",\n";
  out << "  \"kind\": " << json::quote(spec.kind) << ",\n";
  out << "  \"backend\": " << json::quote(spec.backend) << ",\n";
  out << "  \"workload\": " << json::quote(spec.workload) << ",\n";
  out << "  \"scheduling\": {\n";
  out << "    \"policy\": " << json::quote(spec.scheduling_policy) << ",\n";
  out << "    \"isolation\": " << json::quote(spec.isolation) << "\n";
  out << "  },\n";
  out << "  \"overcommit\": {\n";
  out << "    \"mode\": " << json::quote(overcommit_mode_name(spec.overcommit.mode))
      << ",\n";
  out << "    \"max_ratio\": ";
  if (std::isfinite(spec.overcommit.max_ratio)) {
    out << spec.overcommit.max_ratio;
  } else {
    out << "null";
  }
  out << "\n";
  out << "  },\n";
  out << "  \"cpu\": {\n";
  out << "    \"units\": [\n";
  for (std::size_t index = 0; index < spec.cpu_units.size(); ++index) {
    const CpuUnitSpec& unit = spec.cpu_units[index];
    out << "      {\n";
    out << "        \"id\": " << json::quote(unit.id) << ",\n";
    out << "        \"kind\": " << json::quote(unit.kind) << ",\n";
    out << "        \"logical_units\": " << unit.logical_units << ",\n";
    out << "        \"vcpus\": " << unit.vcpus << ",\n";
    out << "        \"threads\": " << unit.threads << ",\n";
    out << "        \"operations\": ";
    write_string_array(out, unit.operations);
    out << ",\n";
    out << "        \"dtypes\": ";
    write_string_array(out, unit.dtypes);
    out << ",\n";
    out << "        \"memory_bytes\": " << unit.memory_bytes << "\n";
    out << "      }" << (index + 1 == spec.cpu_units.size() ? "\n" : ",\n");
  }
  out << "    ]\n";
  out << "  },\n";
  out << "  \"memory\": {\n";
  out << "    \"spaces\": [\n";
  for (std::size_t index = 0; index < spec.memory_spaces.size(); ++index) {
    const MemorySpaceSpec& space = spec.memory_spaces[index];
    out << "      {\n";
    out << "        \"id\": " << json::quote(space.id) << ",\n";
    out << "        \"domain\": " << json::quote(space.domain) << ",\n";
    out << "        \"bytes\": " << space.bytes << ",\n";
    out << "        \"alignment\": " << space.alignment << ",\n";
    out << "        \"local\": " << (space.local ? "true" : "false") << ",\n";
    out << "        \"provenance\": " << json::quote(space.provenance) << "\n";
    out << "      }"
        << (index + 1 == spec.memory_spaces.size() ? "\n" : ",\n");
  }
  out << "    ]\n";
  out << "  },\n";
  out << "  \"gpu\": {\n";
  out << "    \"enabled\": " << (spec.gpu.enabled ? "true" : "false") << ",\n";
  out << "    \"id\": " << json::quote(spec.gpu.id) << ",\n";
  out << "    \"logical_units\": " << spec.gpu.logical_units << ",\n";
  out << "    \"backend\": " << json::quote(spec.gpu.backend) << ",\n";
  out << "    \"vram_bytes\": " << spec.gpu.vram_bytes << ",\n";
  out << "    \"compute_units\": " << spec.gpu.compute_units << ",\n";
  out << "    \"threads\": " << spec.gpu.threads << ",\n";
  out << "    \"operations\": ";
  write_string_array(out, spec.gpu.operations);
  out << ",\n";
  out << "    \"dtypes\": ";
  write_string_array(out, spec.gpu.dtypes);
  out << "\n";
  out << "  },\n";
  out << "  \"storage\": [\n";
  for (std::size_t index = 0; index < spec.storage.size(); ++index) {
    const StorageSpec& storage = spec.storage[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(storage.id) << ",\n";
    out << "      \"kind\": " << json::quote(storage.kind) << ",\n";
    out << "      \"bytes\": " << storage.bytes << ",\n";
    out << "      \"backing\": " << json::quote(storage.backing) << ",\n";
    out << "      \"required\": " << (storage.required ? "true" : "false")
        << ",\n";
    out << "      \"provenance\": " << json::quote(storage.provenance) << "\n";
    out << "    }" << (index + 1 == spec.storage.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"interconnects\": [\n";
  for (std::size_t index = 0; index < spec.interconnects.size(); ++index) {
    const InterconnectSpec& link = spec.interconnects[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(link.id) << ",\n";
    out << "      \"from\": " << json::quote(link.from) << ",\n";
    out << "      \"to\": " << json::quote(link.to) << ",\n";
    out << "      \"mechanism\": " << json::quote(link.mechanism) << ",\n";
    out << "      \"synchronization\": " << json::quote(link.synchronization)
        << ",\n";
    out << "      \"local\": " << (link.local ? "true" : "false") << "\n";
    out << "    }"
        << (index + 1 == spec.interconnects.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"queues\": [\n";
  for (std::size_t index = 0; index < spec.queues.size(); ++index) {
    const QueueSpec& queue = spec.queues[index];
    out << "    {\n";
    out << "      \"id\": " << json::quote(queue.id) << ",\n";
    out << "      \"depth\": " << queue.depth << ",\n";
    out << "      \"policy\": " << json::quote(queue.policy) << "\n";
    out << "    }" << (index + 1 == spec.queues.size() ? "\n" : ",\n");
  }
  out << "  ]\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant::ahr
