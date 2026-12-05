// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/hardware/cpu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

#include "avant/hardware/cgroup.hpp"

#if defined(__linux__)
#include <sched.h>
#include <sys/resource.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <mach/vm_statistics.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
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

void finalize_effective_cpu(CpuInfo& info) {
  const double logical = static_cast<double>(info.logical_cores);
  if (info.affinity_cores == 0) {
    info.affinity_cores = info.logical_cores;
    if (info.affinity_source.empty()) {
      info.affinity_source = "host";
    }
  }
  info.effective_cores = std::min(logical, static_cast<double>(info.affinity_cores));
  if (info.cpu_quota_limited && info.cpu_period_us > 0) {
    const double quota = static_cast<double>(info.cpu_quota_us) /
                         static_cast<double>(info.cpu_period_us);
    if (quota < info.effective_cores) {
      info.effective_cores = quota;
    }
  }
  if (info.cpu_limit_source.empty()) {
    info.cpu_limit_source = info.affinity_source.empty() ? "host" : info.affinity_source;
  }
}

void finalize_effective_memory(HostMemory& memory) {
  if (!memory.total_known) {
    memory.effective_total_bytes = 0;
    memory.effective_available_bytes = 0;
    memory.available_known = false;
    return;
  }
  if (!memory.memory_limited && memory.effective_total_bytes == 0) {
    memory.effective_total_bytes = memory.total_bytes;
  }
  if (!memory.memory_limited) {
    memory.effective_available_bytes = memory.available_bytes;
    if (memory.limit_source.empty()) {
      memory.limit_source = "host";
    }
    return;
  }
  // A limit is known but current usage is not: do not report unknown space as
  // available. The planner will reject requests against this snapshot.
  if (!memory.usage_known) {
    memory.effective_available_bytes = 0;
    memory.available_known = false;
    return;
  }
  if (memory.current_usage_bytes >= memory.effective_total_bytes) {
    memory.effective_available_bytes = 0;
  } else {
    memory.effective_available_bytes = std::min(
        memory.available_bytes,
        memory.effective_total_bytes - memory.current_usage_bytes);
  }
  memory.available_known = true;
}

#if defined(__linux__)
std::optional<std::string> read_text(const std::string& path) {
  std::ifstream file(path);
  if (!file) {
    return std::nullopt;
  }
  std::ostringstream contents;
  contents << file.rdbuf();
  return contents.str();
}

std::optional<std::uint64_t> read_u64(const std::string& path) {
  const auto text = read_text(path);
  if (!text) {
    return std::nullopt;
  }
  std::istringstream values(*text);
  std::uint64_t value = 0;
  if (!(values >> value)) {
    return std::nullopt;
  }
  return value;
}

std::optional<HostMemory> read_proc_meminfo() {
  const auto text = read_text("/proc/meminfo");
  if (!text) {
    return std::nullopt;
  }

  HostMemory memory;
  std::istringstream lines(*text);
  std::string line;
  while (std::getline(lines, line)) {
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
      memory.total_known = true;
    } else if (key == "MemAvailable") {
      memory.available_bytes = value;
      memory.available_known = true;
    }
  }

  if (!memory.total_known) {
    return std::nullopt;
  }
  if (!memory.available_known) {
    memory.available_bytes = 0;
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
  memory.total_known = memory.total_bytes > 0;
  memory.available_known = true;
  return memory;
}

unsigned linux_affinity_cores(std::string& source) {
  cpu_set_t set;
  CPU_ZERO(&set);
  if (sched_getaffinity(0, sizeof(set), &set) == 0) {
    const int count = CPU_COUNT(&set);
    if (count > 0) {
      source = "sched_getaffinity";
      return static_cast<unsigned>(count);
    }
  }
  return 0;
}

void apply_cgroup_cpu(CpuInfo& info) {
  const auto self_cgroup = read_text("/proc/self/cgroup");
  const auto mountinfo = read_text("/proc/self/mountinfo");
  if (!self_cgroup || !mountinfo) {
    return;
  }
  const CgroupLayout layout =
      parse_cgroup_layout(*self_cgroup, *mountinfo);
  if (layout.version == "v2" && !layout.v2_path.empty()) {
    if (const auto cpuset = read_text(layout.v2_path + "/cpuset.cpus.effective")) {
      if (const auto count = parse_cpu_list(*cpuset); count && *count > 0) {
        if (info.affinity_cores == 0 || *count < info.affinity_cores) {
          info.affinity_cores = *count;
          info.affinity_source = "cgroup-v2:cpuset.cpus.effective";
        }
      }
    }
    if (const auto cpu_max = read_text(layout.v2_path + "/cpu.max")) {
      const auto limit = parse_cpu_max(*cpu_max, "cgroup-v2:cpu.max");
      if (limit.found && limit.limited) {
        info.cpu_quota_limited = true;
        info.cpu_quota_us = limit.quota_us;
        info.cpu_period_us = limit.period_us;
        info.cpu_limit_source = limit.source;
      }
    }
  } else if (layout.version == "v1") {
    if (!layout.v1_cpuset_path.empty()) {
      if (const auto cpuset = read_text(layout.v1_cpuset_path + "/cpuset.cpus")) {
        if (const auto count = parse_cpu_list(*cpuset); count && *count > 0) {
          if (info.affinity_cores == 0 || *count < info.affinity_cores) {
            info.affinity_cores = *count;
            info.affinity_source = "cgroup-v1:cpuset.cpus";
          }
        }
      }
    }
    if (!layout.v1_cpu_path.empty()) {
      const auto quota = read_u64(layout.v1_cpu_path + "/cpu.cfs_quota_us");
      const auto period = read_u64(layout.v1_cpu_path + "/cpu.cfs_period_us");
      if (quota && period) {
        const auto limit = parse_cpu_cfs(std::to_string(*quota),
                                         std::to_string(*period),
                                         "cgroup-v1:cpu.cfs_quota_us");
        if (limit.found && limit.limited) {
          info.cpu_quota_limited = true;
          info.cpu_quota_us = limit.quota_us;
          info.cpu_period_us = limit.period_us;
          info.cpu_limit_source = limit.source;
        }
      }
    }
  }
}

void apply_cgroup_memory(HostMemory& memory) {
  const auto self_cgroup = read_text("/proc/self/cgroup");
  const auto mountinfo = read_text("/proc/self/mountinfo");
  if (!self_cgroup || !mountinfo) {
    return;
  }
  const CgroupLayout layout =
      parse_cgroup_layout(*self_cgroup, *mountinfo);
  std::optional<CgroupMemoryLimit> limit;
  if (layout.version == "v2" && !layout.v2_path.empty()) {
    const auto max = read_text(layout.v2_path + "/memory.max");
    const auto current = read_text(layout.v2_path + "/memory.current");
    if (max) {
      limit = parse_memory_max(*max, current ? *current : "0",
                               "cgroup-v2:memory.max");
      if (limit && limit->found && !current) {
        limit->usage_known = false;
      }
    }
  } else if (layout.version == "v1" && !layout.v1_memory_path.empty()) {
    const auto max = read_text(layout.v1_memory_path + "/memory.limit_in_bytes");
    const auto usage = read_text(layout.v1_memory_path + "/memory.usage_in_bytes");
    if (max) {
      limit = parse_memory_v1(*max, usage ? *usage : "0",
                              "cgroup-v1:memory.limit_in_bytes");
      if (limit && limit->found && !usage) {
        limit->usage_known = false;
      }
    }
  }
  if (!limit || !limit->found || !limit->limited) {
    return;
  }
  if (limit->limit_bytes >= memory.total_bytes) {
    return;
  }
  memory.effective_total_bytes = limit->limit_bytes;
  memory.memory_limited = true;
  memory.current_usage_bytes = limit->usage_bytes;
  memory.usage_known = limit->usage_known;
  memory.limit_source = limit->source;
}

Result<CpuInfo> discover_linux() {
  const long online_cores = sysconf(_SC_NPROCESSORS_ONLN);
  if (online_cores <= 0) {
    return Status(StatusCode::unavailable,
                  "could not determine the number of online CPU cores");
  }

  std::optional<HostMemory> memory = read_proc_meminfo();
  if (!memory) {
    memory = read_sysinfo();
  }
  if (!memory || !memory->total_known || memory->total_bytes == 0) {
    return Status(StatusCode::unavailable,
                  "could not determine host memory capacity");
  }

  CpuInfo info;
  info.architecture = architecture_name();
  info.logical_cores = static_cast<unsigned>(online_cores);
  info.host_memory = *memory;
  info.host_memory.effective_total_bytes = info.host_memory.total_bytes;
  info.host_memory.effective_available_bytes = info.host_memory.available_bytes;
  info.affinity_cores = linux_affinity_cores(info.affinity_source);
  apply_cgroup_cpu(info);
  apply_cgroup_memory(info.host_memory);
  finalize_effective_cpu(info);
  finalize_effective_memory(info.host_memory);
  return info;
}
#endif

#if defined(__APPLE__)
std::optional<std::uint64_t> sysctl_u64(const char* name) {
  std::uint64_t value = 0;
  std::size_t size = sizeof(value);
  if (sysctlbyname(name, &value, &size, nullptr, 0) != 0) {
    return std::nullopt;
  }
  return value;
}

std::optional<unsigned> sysctl_unsigned(const char* name) {
  unsigned value = 0;
  std::size_t size = sizeof(value);
  if (sysctlbyname(name, &value, &size, nullptr, 0) != 0) {
    return std::nullopt;
  }
  return value;
}

Result<CpuInfo> discover_macos() {
  const auto cores = sysctl_unsigned("hw.logicalcpu");
  const auto total = sysctl_u64("hw.memsize");
  if (!cores || *cores == 0 || !total || *total == 0) {
    return Status(StatusCode::unavailable,
                  "could not determine macOS CPU or memory capacity");
  }

  CpuInfo info;
  info.architecture = architecture_name();
  info.logical_cores = static_cast<unsigned>(*cores);
  info.affinity_cores = info.logical_cores;
  info.affinity_source = "host";
  info.host_memory.total_bytes = *total;
  info.host_memory.total_known = true;

  vm_size_t page_size = 0;
  vm_statistics64_data_t statistics{};
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  if (host_page_size(mach_host_self(), &page_size) == KERN_SUCCESS &&
      page_size > 0 &&
      host_statistics64(mach_host_self(), HOST_VM_INFO64,
                        reinterpret_cast<host_info64_t>(&statistics),
                        &count) == KERN_SUCCESS) {
    const std::uint64_t free_pages =
        static_cast<std::uint64_t>(statistics.free_count) +
        static_cast<std::uint64_t>(statistics.inactive_count);
    info.host_memory.available_bytes = free_pages * page_size;
    info.host_memory.available_known = true;
  }

  struct rlimit limit {};
  if (getrlimit(RLIMIT_AS, &limit) == 0 && limit.rlim_cur != RLIM_INFINITY &&
      static_cast<std::uint64_t>(limit.rlim_cur) < info.host_memory.total_bytes) {
    info.host_memory.effective_total_bytes = limit.rlim_cur;
    info.host_memory.memory_limited = true;
    info.host_memory.limit_source = "rlimit:RLIMIT_AS";
    info.host_memory.current_usage_bytes = 0;
    info.host_memory.usage_known = false;
  }
  finalize_effective_cpu(info);
  finalize_effective_memory(info.host_memory);
  return info;
}
#endif

#if defined(_WIN32)
Result<CpuInfo> discover_windows() {
  SYSTEM_INFO system_info{};
  GetSystemInfo(&system_info);
  if (system_info.dwNumberOfProcessors == 0) {
    return Status(StatusCode::unavailable,
                  "could not determine Windows logical processor count");
  }

  MEMORYSTATUSEX status{};
  status.dwLength = sizeof(status);
  if (!GlobalMemoryStatusEx(&status)) {
    return Status(StatusCode::unavailable,
                  "could not determine Windows memory capacity");
  }

  CpuInfo info;
  info.architecture = architecture_name();
  info.logical_cores = static_cast<unsigned>(system_info.dwNumberOfProcessors);
  info.affinity_cores = info.logical_cores;
  info.affinity_source = "GetSystemInfo";
  info.host_memory.total_bytes = status.ullTotalPhys;
  info.host_memory.available_bytes = status.ullAvailPhys;
  info.host_memory.total_known = true;
  info.host_memory.available_known = true;
  info.host_memory.effective_total_bytes = info.host_memory.total_bytes;
  info.host_memory.effective_available_bytes = info.host_memory.available_bytes;

  DWORD_PTR process_mask = 0;
  DWORD_PTR system_mask = 0;
  if (GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask)) {
    unsigned count = 0;
    for (unsigned bit = 0; bit < sizeof(DWORD_PTR) * 8; ++bit) {
      if ((process_mask & (static_cast<DWORD_PTR>(1) << bit)) != 0) {
        ++count;
      }
    }
    if (count > 0) {
      info.affinity_cores = count;
      info.affinity_source = "GetProcessAffinityMask";
    }
  }

  finalize_effective_cpu(info);
  finalize_effective_memory(info.host_memory);
  return info;
}
#endif

}  // namespace

Result<CpuInfo> discover_cpu() {
#if defined(__linux__)
  return discover_linux();
#elif defined(__APPLE__)
  return discover_macos();
#elif defined(_WIN32)
  return discover_windows();
#else
  return Status(StatusCode::unsupported,
                "hardware discovery is not implemented for this platform");
#endif
}

}  // namespace avant
