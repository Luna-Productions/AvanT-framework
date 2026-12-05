// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
//
// avant_probe: reports what the host and its drivers expose, and what AvanT
// can actually do with it. It never allocates device memory or runs kernels.
#include <iostream>
#include <string>
#include <string_view>

#include "avant/error.hpp"
#include "avant/report.hpp"
#include "avant/session.hpp"
#include "avant/version.hpp"

namespace {

void print_usage() {
  std::cout << "avant_probe " << avant::kVersionString << "\n"
            << "Usage: avant_probe [--json] [--capabilities] [--version] [--help]\n\n"
            << "  --json          machine-readable report (schema version "
            << avant::kReportSchemaVersion << ")\n"
            << "  --capabilities  list capability maturity without probing the host\n"
            << "  --version       print the tool version\n"
            << "  --help          print this message\n";
}

void print_capabilities() {
  for (const auto& capability : avant::capability_ledger()) {
    std::cout << avant::to_string(capability.maturity) << '\t' << capability.id << '\t'
              << capability.summary << '\n';
  }
}

}  // namespace

int main(int argc, char** argv) {
  bool json = false;

  for (int index = 1; index < argc; ++index) {
    const std::string_view argument = argv[index];
    if (argument == "--json") {
      json = true;
    } else if (argument == "--capabilities") {
      print_capabilities();
      return 0;
    } else if (argument == "--version") {
      std::cout << "avant_probe " << avant::kVersionString << '\n';
      return 0;
    } else if (argument == "--help" || argument == "-h") {
      print_usage();
      return 0;
    } else {
      std::cerr << "unknown argument: " << argument << '\n';
      print_usage();
      return 2;
    }
  }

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

  std::cout << (json ? avant::to_json(*report) : avant::to_text(*report));
  return 0;
}
