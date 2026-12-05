// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <algorithm>
#include <charconv>
#include <climits>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "avant/hardware/capabilities.hpp"
#include "avant/scheduler/planner.hpp"
#include "avant/version.hpp"

namespace {

constexpr int kExitOk = 0;
constexpr int kExitInfeasible = 2;
constexpr int kExitUsage = 64;
constexpr int kExitInternal = 70;

void print_usage() {
  std::cout
      << "AvanT Compute Framework " << avant::kVersion << "\n\n"
      << "Usage:\n"
      << "  avant doctor [--json]\n"
      << "  avant plan --cpu-cores N --ram-gb N [--gpu-count N] [--vram-gb N] "
         "[--json]\n"
      << "  avant --version\n\n"
      << "Commands:\n"
      << "  doctor   Report measured host CPU and host memory capabilities.\n"
      << "  plan     Evaluate a resource request against the measured host.\n\n"
      << "Execution is not implemented in this milestone. A GPU request is\n"
      << "reported as infeasible; AvanT never claims unmeasured GPU capacity.\n\n"
      << "Exit codes: 0 success, 2 infeasible plan, 64 usage, 70 internal.\n";
}

bool parse_uint(std::string_view text, std::uint64_t& value) {
  if (text.empty()) {
    return false;
  }
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const auto result = std::from_chars(begin, end, value);
  return result.ec == std::errc{} && result.ptr == end;
}

std::string human_bytes(std::uint64_t bytes) {
  constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
  constexpr double kMiB = 1024.0 * 1024.0;
  std::ostringstream out;
  out << std::fixed << std::setprecision(1);
  if (bytes >= static_cast<std::uint64_t>(kGiB)) {
    out << static_cast<double>(bytes) / kGiB << " GiB";
  } else {
    out << static_cast<double>(bytes) / kMiB << " MiB";
  }
  return out.str();
}

void print_doctor(const avant::CapabilityReport& report) {
  std::cout << "AvanT " << avant::kVersion << " capability report\n";
  std::cout << "host: " << report.os << "/" << report.architecture << "\n";
  std::cout << "CPU: " << report.cpu.logical_cores << " logical cores\n";
  std::cout << "host RAM: " << human_bytes(report.cpu.host_memory.total_bytes)
            << " total, " << human_bytes(report.cpu.host_memory.available_bytes)
            << " available\n";
  std::cout << "backends:\n";
  for (const auto& backend : report.backends) {
    std::cout << "  " << backend.id << ": "
              << (backend.available ? "available" : "unavailable") << " - "
              << backend.detail << "\n";
  }
  std::cout << "limitations:\n";
  for (const auto& limitation : report.limitations) {
    std::cout << "  - " << limitation << "\n";
  }
}

void print_plan(const avant::ResourceRequest& request,
                const avant::PlanDecision& decision) {
  std::cout << "plan: " << (decision.feasible ? "feasible" : "infeasible")
            << "\n";
  std::cout << "request: " << request.cpu_cores << " CPU cores, "
            << human_bytes(request.ram_bytes) << " RAM";
  if (request.gpu_count > 0 || request.vram_bytes > 0) {
    std::cout << ", " << request.gpu_count << " GPU(s), "
              << human_bytes(request.vram_bytes) << " VRAM";
  }
  std::cout << "\n";
  if (!decision.selected_device.empty()) {
    std::cout << "selected: " << decision.selected_device << "\n";
  }
  std::cout << "reasons:\n";
  for (const auto& reason : decision.reasons) {
    std::cout << "  - " << reason << "\n";
  }
  if (!decision.warnings.empty()) {
    std::cout << "warnings:\n";
    for (const auto& warning : decision.warnings) {
      std::cout << "  - " << warning << "\n";
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string_view> args(argv + 1, argv + argc);
  if (args.empty() || args[0] == "--help" || args[0] == "-h") {
    print_usage();
    return kExitOk;
  }
  if (args[0] == "--version") {
    std::cout << "AvanT " << avant::kVersion << "\n";
    return kExitOk;
  }

  const bool json = std::find(args.begin(), args.end(), "--json") != args.end();
  if (args[0] == "doctor") {
    auto report = avant::discover_capabilities();
    if (!report.ok()) {
      std::cerr << "doctor failed: " << report.status().to_string() << "\n";
      return kExitInternal;
    }
    if (json) {
      std::cout << avant::to_json(report.value());
    } else {
      print_doctor(report.value());
    }
    return kExitOk;
  }

  if (args[0] != "plan") {
    std::cerr << "unknown command: " << args[0] << "\n";
    print_usage();
    return kExitUsage;
  }

  avant::ResourceRequest request;
  bool have_cores = false;
  bool have_ram = false;
  for (std::size_t index = 1; index < args.size(); ++index) {
    const auto arg = args[index];
    if (arg == "--json") {
      continue;
    }
    if (index + 1 >= args.size()) {
      std::cerr << "missing value for " << arg << "\n";
      return kExitUsage;
    }
    std::uint64_t value = 0;
    if (!parse_uint(args[index + 1], value)) {
      std::cerr << "invalid value for " << arg << ": " << args[index + 1]
                << "\n";
      return kExitUsage;
    }
    ++index;

    if (arg == "--cpu-cores") {
      if (value == 0 || value > UINT_MAX) {
        std::cerr << "--cpu-cores must be between 1 and " << UINT_MAX << "\n";
        return kExitUsage;
      }
      request.cpu_cores = static_cast<unsigned>(value);
      have_cores = true;
    } else if (arg == "--ram-gb") {
      if (value > UINT64_MAX / (1024ULL * 1024ULL * 1024ULL)) {
        std::cerr << "--ram-gb is too large\n";
        return kExitUsage;
      }
      request.ram_bytes = value * 1024ULL * 1024ULL * 1024ULL;
      have_ram = true;
    } else if (arg == "--gpu-count") {
      if (value > UINT_MAX) {
        std::cerr << "--gpu-count is too large\n";
        return kExitUsage;
      }
      request.gpu_count = static_cast<unsigned>(value);
    } else if (arg == "--vram-gb") {
      if (value > UINT64_MAX / (1024ULL * 1024ULL * 1024ULL)) {
        std::cerr << "--vram-gb is too large\n";
        return kExitUsage;
      }
      request.vram_bytes = value * 1024ULL * 1024ULL * 1024ULL;
    } else {
      std::cerr << "unknown option: " << arg << "\n";
      return kExitUsage;
    }
  }

  if (!have_cores || !have_ram) {
    std::cerr << "plan requires --cpu-cores and --ram-gb\n";
    return kExitUsage;
  }

  auto cpu = avant::discover_cpu();
  if (!cpu.ok()) {
    std::cerr << "plan failed: " << cpu.status().to_string() << "\n";
    return kExitInternal;
  }

  auto decision = avant::plan(request, cpu.value());
  if (!decision.ok()) {
    std::cerr << "plan failed: " << decision.status().to_string() << "\n";
    return kExitInternal;
  }

  if (json) {
    std::cout << avant::to_json(request, decision.value());
  } else {
    print_plan(request, decision.value());
  }
  return decision.value().feasible ? kExitOk : kExitInfeasible;
}
