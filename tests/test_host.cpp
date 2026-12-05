// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <cstdint>

#include "avant/host.hpp"

AVANT_TEST("host.topology_linux") {
  const avant::HostInfo host = avant::probe_host();

  AVANT_CHECK(host.cpu.logical_cores > 0);
  AVANT_CHECK(host.cpu.physical_cores <= host.cpu.logical_cores);
  AVANT_CHECK(host.discovery == avant::Maturity::implemented ||
              host.discovery == avant::Maturity::partial);

#if defined(__linux__)
  AVANT_CHECK(host.memory.page_size_bytes >= 4096);
  AVANT_CHECK((host.memory.page_size_bytes & (host.memory.page_size_bytes - 1)) == 0);
#endif
}

AVANT_TEST("host.memory_linux") {
#if defined(__linux__)
  const avant::HostInfo host = avant::probe_host();
  AVANT_CHECK(host.memory.total_bytes > 0);
  AVANT_CHECK(host.memory.available_bytes > 0);
  AVANT_CHECK(host.memory.available_bytes <= host.memory.total_bytes);
#endif
}

AVANT_TEST("host.partial_requires_notes") {
  const avant::HostInfo host = avant::probe_host();
  if (host.discovery == avant::Maturity::partial) {
    AVANT_CHECK(!host.notes.empty());
  }
}
