// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "avant/capability.hpp"

AVANT_TEST("capability.ledger_invariants") {
  const auto ledger = avant::capability_ledger();
  AVANT_CHECK(!ledger.empty());

  std::set<std::string> ids;
  for (const auto& record : ledger) {
    AVANT_CHECK(!record.id.empty());
    AVANT_CHECK(!record.summary.empty());
    AVANT_CHECK(ids.insert(std::string(record.id)).second);

    if (record.maturity == avant::Maturity::implemented ||
        record.maturity == avant::Maturity::partial) {
      AVANT_CHECK(!record.evidence.empty());
    }
  }

  const auto* synthetic = avant::find_capability("capacity.synthetic_physical");
  AVANT_CHECK(synthetic != nullptr);
  AVANT_CHECK(synthetic->maturity == avant::Maturity::not_feasible);
  AVANT_CHECK(avant::find_capability("no.such.capability") == nullptr);
}

AVANT_TEST("capability.docs_in_sync") {
  std::ifstream document(std::string(AVANT_DOCS_DIR) + "/capabilities.md");
  AVANT_CHECK(document.good());

  std::ostringstream buffer;
  buffer << document.rdbuf();
  const std::string text = buffer.str();

  for (const auto& record : avant::capability_ledger()) {
    if (text.find(record.id) == std::string::npos) {
      ::avant_test::fail("docs/capabilities.md is missing capability id: " + std::string(record.id),
                         __FILE__, __LINE__);
    }
  }
}
