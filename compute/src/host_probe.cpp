// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "avant/host.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <unistd.h>
#endif

namespace avant {
namespace {

constexpr std::array<std::string_view, 16> kTrackedIsaFeatures{
    "sse4_2",      "avx",      "avx2", "fma",   "f16c", "avx512f", "avx512bw", "avx512_vnni",
    "avx512_bf16", "amx_tile", "neon", "asimd", "sve",  "sve2",    "bf16",     "i8mm",
};

std::optional<std::string> read_line(const std::string& path) {
  std::ifstream stream(path);
  if (!stream) {
    return std::nullopt;
  }
  std::string line;
  if (!std::getline(stream, line)) {
    return std::nullopt;
  }
  return line;
}

std::optional<std::uint64_t> read_uint(const std::string& path) {
  auto line = read_line(path);
  if (!line || line->empty()) {
    return std::nullopt;
  }
  try {
    std::size_t consumed = 0;
    const auto value = std::stoull(*line, &consumed);
    if (consumed == 0) {
      return std::nullopt;
    }
    return static_cast<std::uint64_t>(value);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::vector<std::string> split_ws(const std::string& text) {
  std::istringstream stream(text);
  std::vector<std::string> tokens;
  std::string token;
  while (stream >> token) {
    tokens.push_back(std::move(token));
  }
  return tokens;
}

std::string trim(const std::string& text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const auto last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

#if defined(__linux__)

struct CpuInfoFile {
  std::string model;
  std::uint32_t logical_cores{0};
  std::set<std::pair<unsigned, unsigned>> core_ids;
  std::vector<std::string> raw_flags;
};

CpuInfoFile parse_cpuinfo() {
  CpuInfoFile info;
  std::ifstream stream("/proc/cpuinfo");
  if (!stream) {
    return info;
  }

  std::optional<unsigned> physical_id;
  std::optional<unsigned> core_id;
  bool block_started = false;

  const auto flush = [&] {
    if (block_started) {
      ++info.logical_cores;
      if (physical_id && core_id) {
        info.core_ids.emplace(*physical_id, *core_id);
      }
    }
    block_started = false;
    physical_id.reset();
    core_id.reset();
  };

  std::string line;
  while (std::getline(stream, line)) {
    if (trim(line).empty()) {
      flush();
      continue;
    }
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const std::string key = trim(line.substr(0, colon));
    const std::string value = trim(line.substr(colon + 1));

    if (key == "processor") {
      if (block_started) {
        flush();
      }
      block_started = true;
    } else if (key == "model name" || key == "Model" || key == "Hardware") {
      if (info.model.empty()) {
        info.model = value;
      }
    } else if (key == "physical id") {
      try {
        physical_id = static_cast<unsigned>(std::stoul(value));
      } catch (const std::exception&) {
      }
    } else if (key == "core id") {
      try {
        core_id = static_cast<unsigned>(std::stoul(value));
      } catch (const std::exception&) {
      }
    } else if (key == "flags" || key == "Features") {
      if (info.raw_flags.empty()) {
        info.raw_flags = split_ws(value);
      }
    }
  }
  flush();
  return info;
}

std::uint32_t count_numa_nodes() {
  std::error_code error;
  std::uint32_t count = 0;
  const std::filesystem::path root("/sys/devices/system/node");
  if (!std::filesystem::exists(root, error)) {
    return 0;
  }
  for (const auto& entry : std::filesystem::directory_iterator(root, error)) {
    if (error) {
      break;
    }
    const std::string name = entry.path().filename().string();
    if (name.rfind("node", 0) == 0 && name.size() > 4) {
      const bool digits =
          std::all_of(name.begin() + 4, name.end(), [](char c) { return c >= '0' && c <= '9'; });
      if (digits) {
        ++count;
      }
    }
  }
  return count;
}

#endif  // __linux__

}  // namespace

HostInfo probe_host() {
  HostInfo info;

  const auto keep_features = [&](const std::vector<std::string>& raw) {
    for (const auto feature : kTrackedIsaFeatures) {
      const bool present = std::any_of(raw.begin(), raw.end(),
                                       [&](const std::string& token) { return token == feature; });
      if (present) {
        info.cpu.isa_features.emplace_back(feature);
      }
    }
  };

#if defined(__linux__)
  const CpuInfoFile cpu = parse_cpuinfo();
  info.cpu.model = cpu.model;
  info.cpu.logical_cores = cpu.logical_cores;
  info.cpu.physical_cores = static_cast<std::uint32_t>(cpu.core_ids.size());
  info.cpu.numa_nodes = count_numa_nodes();
  keep_features(cpu.raw_flags);

  const long page_size = ::sysconf(_SC_PAGESIZE);
  if (page_size > 0) {
    info.memory.page_size_bytes = static_cast<std::uint64_t>(page_size);
  }

  const long phys_pages = ::sysconf(_SC_PHYS_PAGES);
  if (phys_pages > 0 && info.memory.page_size_bytes > 0) {
    info.memory.total_bytes = static_cast<std::uint64_t>(phys_pages) * info.memory.page_size_bytes;
  }

  std::ifstream meminfo("/proc/meminfo");
  std::string line;
  while (std::getline(meminfo, line)) {
    if (line.rfind("MemAvailable:", 0) == 0) {
      const auto tokens = split_ws(line);
      if (tokens.size() >= 2) {
        try {
          info.memory.available_bytes = std::stoull(tokens[1]) * 1024ULL;
        } catch (const std::exception&) {
        }
      }
      break;
    }
  }

  if (auto hugepages = read_uint("/sys/kernel/mm/hugepages/hugepages-2048kB/nr_hugepages")) {
    info.memory.hugepages_2m = *hugepages;
  }

  std::vector<std::string> missing;
  if (info.cpu.model.empty()) {
    missing.emplace_back("cpu model");
  }
  if (info.cpu.logical_cores == 0) {
    missing.emplace_back("logical core count");
  }
  if (info.cpu.physical_cores == 0) {
    missing.emplace_back("physical core mapping (no 'physical id'/'core id' in /proc/cpuinfo)");
  }
  if (info.cpu.numa_nodes == 0) {
    missing.emplace_back("NUMA topology (/sys/devices/system/node not exposed)");
  }
  if (info.memory.total_bytes == 0) {
    missing.emplace_back("total memory");
  }
  if (info.memory.available_bytes == 0) {
    missing.emplace_back("available memory (/proc/meminfo)");
  }

  if (missing.empty()) {
    info.discovery = Maturity::implemented;
  } else {
    info.discovery = Maturity::partial;
    std::string notes = "not discovered: ";
    for (std::size_t i = 0; i < missing.size(); ++i) {
      if (i != 0) {
        notes.append("; ");
      }
      notes.append(missing[i]);
    }
    info.notes = std::move(notes);
  }
#else
  info.cpu.logical_cores = std::thread::hardware_concurrency();
  info.discovery = Maturity::partial;
  info.notes =
      "non-Linux host: only logical core count is available; memory, NUMA and ISA "
      "inventory are not implemented for this platform";
#endif

  return info;
}

}  // namespace avant
