// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/hardware/cgroup.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace avant {
namespace {

std::string trim(std::string_view value) {
  const auto begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string_view::npos) {
    return {};
  }
  const auto end = value.find_last_not_of(" \t\r\n");
  return std::string(value.substr(begin, end - begin + 1));
}

bool parse_u64(std::string_view text, std::uint64_t& value) {
  text = std::string_view(text.data(), text.size());
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const auto result = std::from_chars(begin, end, value);
  return result.ec == std::errc{} && result.ptr == end;
}

std::vector<std::string> split(std::string_view text, char delimiter) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto end = text.find(delimiter, start);
    if (end == std::string_view::npos) {
      parts.emplace_back(text.substr(start));
      break;
    }
    parts.emplace_back(text.substr(start, end - start));
    start = end + 1;
  }
  return parts;
}

bool controller_present(std::string_view controllers,
                        std::string_view wanted) {
  for (const auto& part : split(controllers, ',')) {
    if (part == wanted) {
      return true;
    }
  }
  return false;
}

std::string resolve_path(std::string_view mount_point, std::string_view root,
                         std::string_view path) {
  if (path.empty() || path == "/") {
    return std::string(mount_point);
  }
  if (root == "/" || root.empty()) {
    return std::string(mount_point) + std::string(path);
  }
  if (path == root) {
    return std::string(mount_point);
  }
  if (path.starts_with(root) && path.size() > root.size() &&
      path[root.size()] == '/') {
    return std::string(mount_point) + std::string(path.substr(root.size()));
  }
  return std::string(mount_point) + std::string(path);
}

}  // namespace

CgroupLayout parse_cgroup_layout(std::string_view self_cgroup,
                                 std::string_view mountinfo) {
  CgroupLayout layout;

  for (const auto& line : split(self_cgroup, '\n')) {
    if (line.empty()) {
      continue;
    }
    const auto first = line.find(':');
    if (first == std::string::npos) {
      continue;
    }
    const auto second = line.find(':', first + 1);
    if (second == std::string::npos) {
      continue;
    }
    const std::string controllers = line.substr(first + 1, second - first - 1);
    const std::string path = line.substr(second + 1);
    if (controllers.empty()) {
      layout.version = "v2";
      layout.v2_path = path;
      continue;
    }
    if (controller_present(controllers, "cpu")) {
      layout.v1_cpu_path = path;
    }
    if (controller_present(controllers, "cpuset")) {
      layout.v1_cpuset_path = path;
    }
    if (controller_present(controllers, "memory")) {
      layout.v1_memory_path = path;
    }
  }

  for (const auto& line : split(mountinfo, '\n')) {
    const auto tokens = split(line, ' ');
    if (tokens.size() < 8) {
      continue;
    }
    std::size_t separator = 0;
    for (std::size_t index = 6; index < tokens.size(); ++index) {
      if (tokens[index] == "-") {
        separator = index;
        break;
      }
    }
    if (separator == 0 || separator + 1 >= tokens.size()) {
      continue;
    }
    const std::string& root = tokens[3];
    const std::string& mount_point = tokens[4];
    const std::string& filesystem = tokens[separator + 1];
    const std::string& super_options =
        separator + 3 < tokens.size() ? tokens[separator + 3] : tokens.back();

    if (filesystem == "cgroup2") {
      layout.version = "v2";
      layout.v2_mount = mount_point;
      layout.v2_path = resolve_path(mount_point, root, layout.v2_path);
    } else if (filesystem == "cgroup") {
      if (controller_present(super_options, "cpu") ||
          controller_present(super_options, "cpu,cpuacct")) {
        layout.v1_cpu_mount = mount_point;
        layout.v1_cpu_path = resolve_path(mount_point, root, layout.v1_cpu_path);
      }
      if (controller_present(super_options, "cpuset")) {
        layout.v1_cpuset_mount = mount_point;
        layout.v1_cpuset_path =
            resolve_path(mount_point, root, layout.v1_cpuset_path);
      }
      if (controller_present(super_options, "memory")) {
        layout.v1_memory_mount = mount_point;
        layout.v1_memory_path =
            resolve_path(mount_point, root, layout.v1_memory_path);
      }
    }
  }

  if (layout.version != "v2" && (!layout.v1_cpu_path.empty() ||
                                 !layout.v1_memory_path.empty() ||
                                 !layout.v1_cpuset_path.empty())) {
    layout.version = "v1";
  }
  return layout;
}

CgroupCpuLimit parse_cpu_max(std::string_view text, std::string_view source) {
  CgroupCpuLimit limit;
  limit.source = std::string(source);
  const auto tokens = split(trim(text), ' ');
  if (tokens.size() != 2) {
    return limit;
  }
  limit.found = true;
  if (tokens[0] == "max") {
    return limit;
  }
  std::uint64_t quota = 0;
  std::uint64_t period = 0;
  if (!parse_u64(tokens[0], quota) || !parse_u64(tokens[1], period) ||
      period == 0) {
    limit.found = false;
    return limit;
  }
  limit.quota_us = quota;
  limit.period_us = period;
  limit.limited = true;
  limit.effective_cores = static_cast<double>(quota) /
                          static_cast<double>(period);
  return limit;
}

CgroupCpuLimit parse_cpu_cfs(std::string_view quota, std::string_view period,
                             std::string_view source) {
  CgroupCpuLimit limit;
  limit.source = std::string(source);
  const std::string quota_text = trim(quota);
  std::uint64_t quota_value = 0;
  std::uint64_t period_value = 0;
  if (!parse_u64(trim(period), period_value) || period_value == 0) {
    return limit;
  }
  limit.found = true;
  if (quota_text == "-1" ||
      (parse_u64(quota_text, quota_value) &&
       quota_value == std::numeric_limits<std::uint64_t>::max())) {
    return limit;
  }
  if (!parse_u64(quota_text, quota_value)) {
    limit.found = false;
    return limit;
  }
  limit.quota_us = quota_value;
  limit.period_us = period_value;
  limit.limited = true;
  limit.effective_cores =
      static_cast<double>(quota_value) / static_cast<double>(period_value);
  return limit;
}

std::optional<unsigned> parse_cpu_list(std::string_view text) {
  const std::string value = trim(text);
  if (value.empty()) {
    return std::nullopt;
  }
  unsigned count = 0;
  for (const auto& part : split(value, ',')) {
    if (part.empty()) {
      return std::nullopt;
    }
    const auto dash = part.find('-');
    std::uint64_t first = 0;
    std::uint64_t last = 0;
    if (dash == std::string::npos) {
      if (!parse_u64(part, first)) {
        return std::nullopt;
      }
      last = first;
    } else {
      if (!parse_u64(part.substr(0, dash), first) ||
          !parse_u64(part.substr(dash + 1), last) || last < first) {
        return std::nullopt;
      }
    }
    const std::uint64_t span = last - first;
    if (span >= std::numeric_limits<unsigned>::max() - count) {
      return std::nullopt;
    }
    count += static_cast<unsigned>(span + 1);
  }
  return count;
}

CgroupMemoryLimit parse_memory_max(std::string_view limit,
                                   std::string_view current,
                                   std::string_view source) {
  CgroupMemoryLimit result;
  result.source = std::string(source);
  const std::string limit_text = trim(limit);
  if (limit_text.empty()) {
    return result;
  }
  result.found = true;
  if (limit_text != "max") {
    std::uint64_t bytes = 0;
    if (!parse_u64(limit_text, bytes)) {
      result.found = false;
      return result;
    }
    result.limit_bytes = bytes;
    result.limited = true;
  }
  const std::string usage_text = trim(current);
  if (!usage_text.empty() && usage_text != "max") {
    std::uint64_t usage = 0;
    if (parse_u64(usage_text, usage)) {
      result.usage_bytes = usage;
      result.usage_known = true;
    }
  }
  return result;
}

CgroupMemoryLimit parse_memory_v1(std::string_view limit,
                                  std::string_view usage,
                                  std::string_view source) {
  CgroupMemoryLimit result;
  result.source = std::string(source);
  std::uint64_t bytes = 0;
  if (!parse_u64(trim(limit), bytes)) {
    return result;
  }
  result.found = true;
  // The kernel reports a near-2^63 value for an unlimited v1 controller.
  if (bytes < (1ULL << 60)) {
    result.limit_bytes = bytes;
    result.limited = true;
  }
  std::uint64_t used = 0;
  if (parse_u64(trim(usage), used)) {
    result.usage_bytes = used;
    result.usage_known = true;
  }
  return result;
}

}  // namespace avant
