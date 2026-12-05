// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <string>

#include "avant/version.hpp"

AVANT_TEST("core.version_string") {
  AVANT_CHECK_EQ(std::string(avant::kVersionString), std::string("0.1.0"));
  AVANT_CHECK_EQ(std::string(avant::kReleaseStage), std::string("foundation"));
  AVANT_CHECK_EQ(avant::kVersionMajor, 0);
  AVANT_CHECK(!avant::build_info().empty());
}
