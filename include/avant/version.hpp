// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string_view>

namespace avant {

inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 4;
inline constexpr int kVersionPatch = 0;
inline constexpr std::string_view kVersion = "0.4.0";

// External contract identifiers. Bump the major part only for breaking changes.
inline constexpr std::string_view kVersionSchema = "avant.version/v1";
inline constexpr std::string_view kCapabilitiesSchema = "avant.capabilities/v1";
inline constexpr std::string_view kPlanSchema = "avant.plan/v1";
inline constexpr std::string_view kExecutionSchema = "avant.execution/v1";
inline constexpr std::string_view kFabricSchema = "avant.fabric/v1";
inline constexpr std::string_view kRequestSchema = "avant.request/v1";
inline constexpr std::string_view kHardwareDefinitionSchema =
    "avant.hardware/v1";
inline constexpr std::string_view kDeviceSchema = "avant.device/v1";
inline constexpr std::string_view kProfileSchema = "avant.profile/v1";
inline constexpr std::string_view kBuildSchema = "avant.build/v1";
inline constexpr std::string_view kArchitectureSchema =
    "avant.architecture/v1";
inline constexpr std::string_view kCompiledSchema = "avant.compiled/v1";
inline constexpr std::string_view kEvolutionSchema = "avant.evolution/v1";
inline constexpr std::string_view kWorkloadSchema = "avant.workload/v1";
inline constexpr std::string_view kWorkloadExecutionSchema =
    "avant.workload-execution/v1";
inline constexpr std::string_view kAhrMachineSchema = "avant.ahr/v1";
inline constexpr std::string_view kAhrValidationSchema =
    "avant.ahr-validation/v1";
inline constexpr std::string_view kAhrBuildSchema = "avant.ahr-build/v1";
inline constexpr std::string_view kAhrCapacitySchema = "avant.ahr-capacity/v1";

}  // namespace avant
