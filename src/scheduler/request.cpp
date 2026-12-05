// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/scheduler/request.hpp"

#include "avant/version.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>

#include "avant/core/json.hpp"

namespace avant {
namespace {

Result<std::uint64_t> unsigned_member(const json::Value& object,
                                      std::string_view name) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "missing required field '" + std::string(name) + "'");
  }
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

}  // namespace

Result<ResourceRequest> parse_request(std::string_view text) {
  auto document = json::parse(text);
  if (!document.ok()) {
    return document.status();
  }
  if (!document.value().is_object()) {
    return Status(StatusCode::invalid_argument,
                  "request document must be a JSON object");
  }
  const auto& root = document.value();
  const json::Value* schema = root.find("schema");
  if (schema == nullptr || !schema->is_string() ||
      schema->string != kRequestSchema) {
    return Status(StatusCode::invalid_argument,
                  "request schema must be '" + std::string(kRequestSchema) +
                      "'");
  }

  ResourceRequest request;
  if (const json::Value* workload = root.find("workload");
      workload != nullptr) {
    if (!workload->is_string() || workload->string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "workload must be a non-empty string");
    }
    request.workload = workload->string;
  }
  if (const json::Value* operation = root.find("operation");
      operation != nullptr) {
    if (!operation->is_string() || operation->string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "operation must be a non-empty string");
    }
    request.operation = operation->string;
  }
  if (const json::Value* framework = root.find("framework");
      framework != nullptr) {
    if (!framework->is_string() || framework->string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "framework must be a non-empty string");
    }
    request.framework = framework->string;
  }

  const json::Value* resources = root.find("resources");
  if (resources == nullptr) {
    return Status(StatusCode::invalid_argument,
                  "missing required object 'resources'");
  }
  if (!resources->is_object()) {
    return Status(StatusCode::invalid_argument,
                  "'resources' must be an object");
  }

  auto cpu_cores = unsigned_member(*resources, "cpu_cores");
  if (!cpu_cores.ok()) {
    return cpu_cores.status();
  }
  if (cpu_cores.value() == 0 ||
      cpu_cores.value() > std::numeric_limits<unsigned>::max()) {
    return Status(StatusCode::invalid_argument,
                  "resources.cpu_cores must be between 1 and 4294967295");
  }
  request.cpu_cores = static_cast<unsigned>(cpu_cores.value());

  const bool has_ram_bytes = resources->find("ram_bytes") != nullptr;
  const bool has_ram_mb = resources->find("ram_mb") != nullptr;
  const bool has_ram_gb = resources->find("ram_gb") != nullptr;
  if (static_cast<int>(has_ram_bytes) + static_cast<int>(has_ram_mb) +
          static_cast<int>(has_ram_gb) !=
      1) {
    return Status(StatusCode::invalid_argument,
                  "resources must contain exactly one of ram_bytes, ram_mb or "
                  "ram_gb");
  }
  if (has_ram_bytes) {
    auto value = unsigned_member(*resources, "ram_bytes");
    if (!value.ok()) {
      return value.status();
    }
    request.ram_bytes = value.value();
  } else if (has_ram_mb) {
    auto value = unsigned_member(*resources, "ram_mb");
    if (!value.ok()) {
      return value.status();
    }
    if (value.value() >
        std::numeric_limits<std::uint64_t>::max() / (1024ULL * 1024ULL)) {
      return Status(StatusCode::invalid_argument,
                    "resources.ram_mb is too large");
    }
    request.ram_bytes = value.value() * 1024ULL * 1024ULL;
  } else {
    auto value = unsigned_member(*resources, "ram_gb");
    if (!value.ok()) {
      return value.status();
    }
    if (value.value() >
        std::numeric_limits<std::uint64_t>::max() /
            (1024ULL * 1024ULL * 1024ULL)) {
      return Status(StatusCode::invalid_argument,
                    "resources.ram_gb is too large");
    }
    request.ram_bytes = value.value() * 1024ULL * 1024ULL * 1024ULL;
  }
  if (request.ram_bytes == 0) {
    return Status(StatusCode::invalid_argument,
                  "requested RAM must be greater than zero");
  }

  if (resources->find("gpu_count") != nullptr) {
    auto value = unsigned_member(*resources, "gpu_count");
    if (!value.ok()) {
      return value.status();
    }
    if (value.value() > std::numeric_limits<unsigned>::max()) {
      return Status(StatusCode::invalid_argument,
                    "resources.gpu_count is too large");
    }
    request.gpu_count = static_cast<unsigned>(value.value());
  }
  const bool has_vram_bytes = resources->find("vram_bytes") != nullptr;
  const bool has_vram_mb = resources->find("vram_mb") != nullptr;
  const bool has_vram_gb = resources->find("vram_gb") != nullptr;
  if (static_cast<int>(has_vram_bytes) + static_cast<int>(has_vram_mb) +
          static_cast<int>(has_vram_gb) >
      1) {
    return Status(StatusCode::invalid_argument,
                  "resources may contain at most one of vram_bytes, vram_mb or "
                  "vram_gb");
  }
  if (has_vram_bytes) {
    auto value = unsigned_member(*resources, "vram_bytes");
    if (!value.ok()) {
      return value.status();
    }
    request.vram_bytes = value.value();
  } else if (has_vram_mb) {
    auto value = unsigned_member(*resources, "vram_mb");
    if (!value.ok()) {
      return value.status();
    }
    if (value.value() >
        std::numeric_limits<std::uint64_t>::max() / (1024ULL * 1024ULL)) {
      return Status(StatusCode::invalid_argument,
                    "resources.vram_mb is too large");
    }
    request.vram_bytes = value.value() * 1024ULL * 1024ULL;
  } else if (has_vram_gb) {
    auto value = unsigned_member(*resources, "vram_gb");
    if (!value.ok()) {
      return value.status();
    }
    if (value.value() >
        std::numeric_limits<std::uint64_t>::max() /
            (1024ULL * 1024ULL * 1024ULL)) {
      return Status(StatusCode::invalid_argument,
                    "resources.vram_gb is too large");
    }
    request.vram_bytes = value.value() * 1024ULL * 1024ULL * 1024ULL;
  }
  return request;
}

std::string to_json(const ResourceRequest& request) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(kRequestSchema) << ",\n";
  out << "  \"workload\": " << json::quote(request.workload) << ",\n";
  out << "  \"operation\": " << json::quote(request.operation) << ",\n";
  out << "  \"framework\": " << json::quote(request.framework) << ",\n";
  out << "  \"resources\": {\n";
  out << "    \"cpu_cores\": " << request.cpu_cores << ",\n";
  out << "    \"ram_bytes\": " << request.ram_bytes << ",\n";
  out << "    \"gpu_count\": " << request.gpu_count << ",\n";
  out << "    \"vram_bytes\": " << request.vram_bytes << "\n";
  out << "  }\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
