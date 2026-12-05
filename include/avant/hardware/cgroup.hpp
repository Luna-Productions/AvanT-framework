// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace avant {

// Parsed cgroup CPU constraint. limited == false means unlimited;
// quota_us == 0 with limited == true is a zero quota.
struct CgroupCpuLimit {
  bool found = false;
  bool limited = false;
  std::uint64_t quota_us = 0;
  std::uint64_t period_us = 0;
  double effective_cores = 0.0;
  std::string source;
};

// Parsed cgroup memory constraint. limited == false means unlimited;
// limit_bytes == 0 with limited == true is a zero-byte limit.
struct CgroupMemoryLimit {
  bool found = false;
  bool limited = false;
  std::uint64_t limit_bytes = 0;
  std::uint64_t usage_bytes = 0;
  bool usage_known = false;
  std::string source;
};

struct CgroupLayout {
  std::string version = "none";
  std::string v2_path;
  std::string v2_mount;
  std::string v1_cpu_path;
  std::string v1_cpu_mount;
  std::string v1_cpuset_path;
  std::string v1_cpuset_mount;
  std::string v1_memory_path;
  std::string v1_memory_mount;
};

// Parses /proc/self/cgroup and /proc/self/mountinfo. The parser is pure so it
// can be tested with fixtures on any host.
[[nodiscard]] CgroupLayout parse_cgroup_layout(std::string_view self_cgroup,
                                               std::string_view mountinfo);

[[nodiscard]] CgroupCpuLimit parse_cpu_max(std::string_view text,
                                           std::string_view source);
[[nodiscard]] CgroupCpuLimit parse_cpu_cfs(std::string_view quota,
                                           std::string_view period,
                                           std::string_view source);
[[nodiscard]] std::optional<unsigned> parse_cpu_list(std::string_view text);

[[nodiscard]] CgroupMemoryLimit parse_memory_max(std::string_view limit,
                                                 std::string_view current,
                                                 std::string_view source);
[[nodiscard]] CgroupMemoryLimit parse_memory_v1(std::string_view limit,
                                                std::string_view usage,
                                                std::string_view source);

}  // namespace avant
