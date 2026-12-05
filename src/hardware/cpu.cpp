// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/hardware/cpu.hpp"

#include <cstdint>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

#if defined(__linux__)
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

namespace avant {
namespace {

std::string architecture_name() {
#if defined(__x86_64__) || defined(_M_X64)
  return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
  return "aarch64";
#elif defined(__i386__) || defined(_M_IX86)
  return "x86";
#else
  return "unknown";
#endif
}

#if defined(__linux__)
std::optional<HostMemory> read_proc_meminfo() {
  std::ifstream file("/proc/meminfo");
  if (!file) {
    return std::nullopt;
  }

  HostMemory memory;
  std::string line;
  while (std::getline(file, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }

    const std::string key = line.substr(0, colon);
    std::istringstream values(line.substr(colon + 1));
    std::uint64_t value = 0;
    std::string unit;
    if (!(values >> value)) {
      continue;
    }
    values >> unit;
    if (unit == "kB") {
      value *= 1024;
    }

    if (key == "MemTotal") {
      memory.total_bytes = value;
    } else if (key == "MemAvailable") {
      memory.available_bytes = value;
    }
  }

  if (memory.total_bytes == 0) {
    return std::nullopt;
  }
  return memory;
}

HostMemory read_sysinfo() {
  struct sysinfo info {};
  HostMemory memory;
  if (sysinfo(&info) != 0) {
    return memory;
  }
  memory.total_bytes = static_cast<std::uint64_t>(info.totalram) * info.mem_unit;
  memory.available_bytes = static_cast<std::uint64_t>(info.freeram) * info.mem_unit;
  return memory;
}
#endif

}  // namespace

Result<CpuInfo> discover_cpu() {
#if defined(__linux__)
  const long online_cores = sysconf(_SC_NPROCESSORS_ONLN);
  if (online_cores <= 0) {
    return Status(StatusCode::unavailable,
                  "could not determine the number of online CPU cores");
  }

  std::optional<HostMemory> memory = read_proc_meminfo();
  if (!memory) {
    memory = read_sysinfo();
  }
  if (!memory || memory->total_bytes == 0) {
    return Status(StatusCode::unavailable,
                  "could not determine host memory capacity");
  }

  CpuInfo info;
  info.architecture = architecture_name();
  info.logical_cores = static_cast<unsigned>(online_cores);
  info.host_memory = *memory;
  return info;
#else
  return Status(
      StatusCode::unsupported,
      "CPU discovery is implemented for Linux in the 0.1 foundation milestone");
#endif
}

}  // namespace avant
