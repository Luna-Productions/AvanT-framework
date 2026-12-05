// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cmath>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avant/core/json.hpp"
#include "avant/device/device.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

constexpr std::uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;

Result<std::uint64_t> optional_unsigned_member(const json::Value& object,
                                               std::string_view name,
                                               std::uint64_t fallback) {
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return fallback;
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

Result<std::vector<std::string>> optional_string_array(
    const json::Value& object, std::string_view name, bool& present) {
  present = false;
  const json::Value* value = object.find(name);
  if (value == nullptr) {
    return std::vector<std::string>{};
  }
  present = true;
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

}  // namespace

const std::vector<HardwareProfile>& hardware_profiles() {
  static const std::vector<HardwareProfile> profiles = {
      {
          .id = "general",
          .category = "general_compute",
          .description =
              "General CPU-backed artificial hardware for non-specialized AI "
              "and compute tasks.",
          .requirements =
              {.cpu_cores = 1,
               .ram_bytes = 1 * kGiB,
               .gpu_count = 0,
               .vram_bytes = 0,
               .operations = {"matmul"},
               .dtypes = {"uint64"},
               .accelerator_required = false},
          .detail =
              "The default profile. It configures a logical CPU device and "
              "host-memory domain without requesting an accelerator.",
      },
      {
          .id = "inference",
          .category = "inference",
          .description =
              "CPU reference configuration for inference-shaped AI work.",
          .requirements =
              {.cpu_cores = 2,
               .ram_bytes = 2 * kGiB,
               .gpu_count = 0,
               .vram_bytes = 0,
               .operations = {"matmul"},
               .dtypes = {"uint64"},
               .accelerator_required = false},
          .detail =
              "Uses CPU execution explicitly. It does not claim GPU "
              "acceleration or device VRAM. An accelerator profile can be "
              "added when a real GPU backend exists.",
      },
      {
          .id = "training",
          .category = "training",
          .description =
              "Accelerator-oriented training configuration with tensor "
              "compute and host-memory staging.",
          .requirements =
              {.cpu_cores = 4,
               .ram_bytes = 8 * kGiB,
               .gpu_count = 1,
               .vram_bytes = 16 * kGiB,
               .operations = {"matmul"},
               .dtypes = {"float32"},
               .accelerator_required = true},
          .detail =
              "The profile is declarative. It currently cannot be built "
              "because no GPU backend or device-memory allocator exists. "
              "AvanT rejects it instead of substituting CPU execution.",
      },
      {
          .id = "fine-tuning",
          .category = "fine_tuning",
          .description =
              "Accelerator-oriented fine-tuning configuration for trainable "
              "parameter and optimizer-state memory.",
          .requirements =
              {.cpu_cores = 4,
               .ram_bytes = 16 * kGiB,
               .gpu_count = 1,
               .vram_bytes = 24 * kGiB,
               .operations = {"matmul"},
               .dtypes = {"float32"},
               .accelerator_required = true},
          .detail =
              "The profile describes a target configuration only. It does "
              "not modify weights or perform fine-tuning. It is rejected "
              "until a real accelerator and device-memory backend exist.",
      },
  };
  return profiles;
}

const HardwareProfile* find_hardware_profile(std::string_view id) {
  for (const auto& profile : hardware_profiles()) {
    if (profile.id == id) {
      return &profile;
    }
  }
  return nullptr;
}

Result<HardwareProfile> parse_hardware_profile(std::string_view text) {
  auto document = json::parse(text);
  if (!document.ok()) {
    return document.status();
  }
  if (!document.value().is_object()) {
    return Status(StatusCode::invalid_argument,
                  "profile document must be a JSON object");
  }
  const auto& root = document.value();
  const json::Value* schema = root.find("schema");
  if (schema == nullptr || !schema->is_string() ||
      schema->string != kProfileSchema) {
    return Status(StatusCode::invalid_argument,
                  "profile schema must be '" + std::string(kProfileSchema) +
                      "'");
  }
  const json::Value* profile = root.find("profile");
  if (profile == nullptr || !profile->is_object()) {
    return Status(StatusCode::invalid_argument,
                  "profile document requires a 'profile' object");
  }
  bool has_id = false;
  auto id = optional_string_member(*profile, "id", has_id);
  if (!id.ok()) {
    return id.status();
  }
  if (!has_id || id.value().empty()) {
    return Status(StatusCode::invalid_argument,
                  "profile requires a non-empty 'id'");
  }
  bool has_category = false;
  auto category = optional_string_member(*profile, "category", has_category);
  if (!category.ok()) {
    return category.status();
  }
  if (!has_category || category.value().empty()) {
    return Status(StatusCode::invalid_argument,
                  "profile requires a non-empty 'category'");
  }
  bool has_description = false;
  auto description =
      optional_string_member(*profile, "description", has_description);
  if (!description.ok()) {
    return description.status();
  }
  bool has_detail = false;
  auto detail = optional_string_member(*profile, "detail", has_detail);
  if (!detail.ok()) {
    return detail.status();
  }
  const json::Value* requirements = profile->find("requirements");
  if (requirements == nullptr || !requirements->is_object()) {
    return Status(StatusCode::invalid_argument,
                  "profile requires a 'requirements' object");
  }

  ProfileRequirements parsed_requirements;
  auto cpu = optional_unsigned_member(*requirements, "cpu_cores", 1);
  if (!cpu.ok()) {
    return cpu.status();
  }
  if (cpu.value() > std::numeric_limits<unsigned>::max()) {
    return Status(StatusCode::invalid_argument,
                  "requirements.cpu_cores is too large");
  }
  parsed_requirements.cpu_cores = static_cast<unsigned>(cpu.value());
  auto ram = optional_unsigned_member(*requirements, "ram_bytes", 0);
  if (!ram.ok()) {
    return ram.status();
  }
  parsed_requirements.ram_bytes = ram.value();
  auto gpu = optional_unsigned_member(*requirements, "gpu_count", 0);
  if (!gpu.ok()) {
    return gpu.status();
  }
  if (gpu.value() > std::numeric_limits<unsigned>::max()) {
    return Status(StatusCode::invalid_argument,
                  "requirements.gpu_count is too large");
  }
  parsed_requirements.gpu_count = static_cast<unsigned>(gpu.value());
  auto vram = optional_unsigned_member(*requirements, "vram_bytes", 0);
  if (!vram.ok()) {
    return vram.status();
  }
  parsed_requirements.vram_bytes = vram.value();

  bool has_operations = false;
  auto operations =
      optional_string_array(*requirements, "operations", has_operations);
  if (!operations.ok()) {
    return operations.status();
  }
  if (has_operations) {
    parsed_requirements.operations = operations.value();
  }
  bool has_dtypes = false;
  auto dtypes = optional_string_array(*requirements, "dtypes", has_dtypes);
  if (!dtypes.ok()) {
    return dtypes.status();
  }
  if (has_dtypes) {
    parsed_requirements.dtypes = dtypes.value();
  }
  if (const json::Value* accelerator =
          requirements->find("accelerator_required");
      accelerator != nullptr) {
    if (!accelerator->is_boolean()) {
      return Status(StatusCode::invalid_argument,
                    "requirements.accelerator_required must be a boolean");
    }
    parsed_requirements.accelerator_required = accelerator->boolean;
  }

  return HardwareProfile{
      .id = id.value(),
      .category = category.value(),
      .description = description.value(),
      .requirements = std::move(parsed_requirements),
      .detail = detail.value(),
  };
}

std::string to_json(const HardwareProfileReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"profiles\": [\n";
  for (std::size_t index = 0; index < report.profiles.size(); ++index) {
    const auto& profile = report.profiles[index];
    const auto& requirements = profile.requirements;
    out << "    {\n";
    out << "      \"id\": " << json::quote(profile.id) << ",\n";
    out << "      \"category\": " << json::quote(profile.category) << ",\n";
    out << "      \"description\": " << json::quote(profile.description)
        << ",\n";
    out << "      \"requirements\": {\n";
    out << "        \"cpu_cores\": " << requirements.cpu_cores << ",\n";
    out << "        \"ram_bytes\": " << requirements.ram_bytes << ",\n";
    out << "        \"gpu_count\": " << requirements.gpu_count << ",\n";
    out << "        \"vram_bytes\": " << requirements.vram_bytes << ",\n";
    out << "        \"operations\": "
        << json::array(requirements.operations) << ",\n";
    out << "        \"dtypes\": " << json::array(requirements.dtypes) << ",\n";
    out << "        \"accelerator_required\": "
        << (requirements.accelerator_required ? "true" : "false") << "\n";
    out << "      },\n";
    out << "      \"detail\": " << json::quote(profile.detail) << "\n";
    out << "    }" << (index + 1 == report.profiles.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"limitations\": " << json::array(report.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
