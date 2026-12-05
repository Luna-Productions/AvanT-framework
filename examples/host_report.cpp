// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
//
// Reports host and backend discovery through the public API. This example
// prints observations only; it does not allocate or execute anything.
#include <cstddef>
#include <iostream>
#include <string>

#include "avant/error.hpp"
#include "avant/report.hpp"
#include "avant/session.hpp"

int main() {
  avant::Session session;
  if (const auto status = session.probe(); !status) {
    std::cerr << "probe failed: " << avant::format(status.error()) << '\n';
    return 1;
  }

  const auto report = session.report();
  if (!report) {
    std::cerr << "report failed: " << avant::format(report.error()) << '\n';
    return 1;
  }

  const auto& host = report->host;
  std::cout << "AvanT " << report->avant_version << " on "
            << (host.cpu.model.empty() ? "unknown host" : host.cpu.model) << '\n';
  std::cout << "  " << host.cpu.logical_cores << " logical cores, " << host.cpu.physical_cores
            << " physical cores, " << host.cpu.numa_nodes << " NUMA nodes\n";

  for (const auto& backend : report->backends) {
    std::cout << "  " << avant::to_string(backend.backend) << ": "
              << avant::to_string(backend.availability) << " (" << backend.devices.size()
              << " device(s), execution " << avant::to_string(backend.execution) << ")\n";
  }

  std::size_t implemented = 0;
  std::size_t total = 0;
  for (const auto& capability : report->capabilities) {
    ++total;
    if (capability.maturity == avant::Maturity::implemented) {
      ++implemented;
    }
  }
  std::cout << "  capabilities: " << implemented << " implemented of " << total
            << " tracked; see docs/capabilities.md\n";
  return 0;
}
