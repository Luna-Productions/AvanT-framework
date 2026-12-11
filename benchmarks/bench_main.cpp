// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "avant/ahr/machine.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/runtime/execution.hpp"

namespace {

struct Options {
  std::string operation = "matmul";
  std::string dtype = "uint64";
  unsigned matrix_size = 64;
  unsigned threads = 1;
  unsigned warmup = 0;
  unsigned samples = 5;
  bool capabilities_only = false;
};

unsigned clamp_threads(const avant::CpuInfo& cpu, unsigned requested) {
  const auto limit = std::max(1u, static_cast<unsigned>(
                                    std::floor(std::max(0.0, cpu.effective_cores))));
  return std::min(std::max(1u, requested), limit);
}

std::uint64_t choose_memory_bytes(const avant::CpuInfo& cpu) {
  const auto available = cpu.host_memory.effective_available_bytes;
  if (available < 16ull * 1024 * 1024) {
    return 0;
  }
  return std::min<std::uint64_t>(256ull * 1024 * 1024, available / 2);
}

std::string unit_kind(const std::string& operation) {
  if (operation == "matmul") {
    return "matrix";
  }
  if (operation == "attention" || operation == "layer_norm") {
    return "tensor";
  }
  if (operation == "reduce_sum") {
    return "reduction";
  }
  if (operation == "transpose") {
    return "transform";
  }
  return "vector";
}

int run(const Options& options) {
  auto capabilities = avant::discover_capabilities();
  if (!capabilities.ok()) {
    std::cerr << "benchmark: host discovery failed: "
              << capabilities.status().to_string() << "\n";
    return 1;
  }

  if (options.capabilities_only) {
    std::cout << avant::to_json(capabilities.value()) << "\n";
    return 0;
  }

  const auto& cpu = capabilities.value().cpu;
  const unsigned threads = clamp_threads(cpu, options.threads);
  const auto memory_bytes = choose_memory_bytes(cpu);
  if (memory_bytes == 0) {
    std::cerr << "benchmark: effective host memory is below 16 MiB\n";
    return 1;
  }

  avant::ahr::MachineSpec spec;
  spec.schema = "avant.ahr/v1";
  spec.id = "ahr:benchmark";
  spec.kind = "cpu";
  spec.backend = "auto";
  spec.workload = "general";
  spec.scheduling_policy = "fifo";
  spec.isolation = "process-local";

  avant::ahr::CpuUnitSpec unit;
  unit.id = "cpu:0";
  unit.kind = unit_kind(options.operation);
  unit.vcpus = threads;
  unit.threads = threads;
  unit.operations = {options.operation};
  unit.dtypes = {options.dtype};
  spec.cpu_units.push_back(unit);

  avant::ahr::MemorySpaceSpec space;
  space.id = "ram:0";
  space.domain = "host_ram";
  space.bytes = memory_bytes;
  spec.memory_spaces.push_back(space);

  auto build = avant::ahr::build_machine(spec);
  if (!build.ok()) {
    std::cerr << "benchmark: AHNR build failed: "
              << build.status().to_string() << "\n";
    return 2;
  }
  if (!build.value().accepted) {
    std::cerr << avant::ahr::to_json(build.value()) << "\n";
    return 3;
  }

  std::cout << "{\"schema\":\"avant.bench/v1\""
            << ",\"operation\":\"" << options.operation << "\""
            << ",\"dtype\":\"" << options.dtype << "\""
            << ",\"matrix_size\":" << options.matrix_size
            << ",\"requested_threads\":" << options.threads
            << ",\"threads\":" << threads
            << ",\"warmup\":" << options.warmup
            << ",\"memory_bytes\":" << memory_bytes
            << ",\"samples\":[";

  auto execute = [&]() {
    avant::DeviceExecutionRequest request;
    request.operation = options.operation;
    request.dtype = options.dtype;
    request.matrix_size = options.matrix_size;
    request.threads = threads;
    request.timeout_ms = 0;
    return avant::ahr::execute_machine(build.value(), request);
  };

  for (unsigned warmup = 0; warmup < options.warmup; ++warmup) {
    auto report = execute();
    if (!report.ok()) {
      std::cerr << "benchmark: warm-up execution failed: "
                << report.status().to_string() << "\n";
      return 4;
    }
  }

  bool first = true;
  for (unsigned sample = 0; sample < options.samples; ++sample) {
    auto report = execute();
    if (!report.ok()) {
      std::cerr << "benchmark: execution failed: "
                << report.status().to_string() << "\n";
      return 4;
    }
    if (!first) {
      std::cout << ",";
    }
    first = false;
    std::cout << avant::to_json(report.value());
  }
  std::cout << "]}\n";
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto next = [&](const char* name) -> std::string {
      if (i + 1 >= argc) {
        std::cerr << "benchmark: missing value for " << name << "\n";
        std::exit(64);
      }
      return argv[++i];
    };
    if (arg == "--operation") {
      options.operation = next("--operation");
    } else if (arg == "--dtype") {
      options.dtype = next("--dtype");
    } else if (arg == "--matrix-size") {
      options.matrix_size =
          static_cast<unsigned>(std::stoul(next("--matrix-size")));
    } else if (arg == "--threads") {
      options.threads = static_cast<unsigned>(std::stoul(next("--threads")));
    } else if (arg == "--warmup") {
      options.warmup = static_cast<unsigned>(std::stoul(next("--warmup")));
    } else if (arg == "--samples") {
      options.samples = static_cast<unsigned>(std::stoul(next("--samples")));
    } else if (arg == "--capabilities") {
      options.capabilities_only = true;
    } else if (arg == "--help" || arg == "-h") {
      std::cout
          << "usage: avant_bench [--operation NAME] [--dtype NAME]\n"
             "                   [--matrix-size N] [--threads N]\n"
             "                   [--warmup N] [--samples N] [--capabilities]\n";
      return 0;
    } else {
      std::cerr << "benchmark: unknown option " << arg << "\n";
      return 64;
    }
  }
  if (options.samples == 0) {
    std::cerr << "benchmark: --samples must be positive\n";
    return 64;
  }
  return run(options);
}
