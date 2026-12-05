// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <string>
#include <string_view>

#include "avant/error.hpp"

AVANT_TEST("error.result_and_format") {
  avant::Result<int> value = 42;
  AVANT_CHECK(value.has_value());
  AVANT_CHECK_EQ(*value, 42);

  auto missing = avant::fail(avant::ErrorCode::not_found, "device missing", "cuda:3");
  avant::Result<int> failure = missing;
  AVANT_CHECK(!failure.has_value());
  AVANT_CHECK(failure.error().code == avant::ErrorCode::not_found);
  AVANT_CHECK_EQ(avant::format(failure.error()), std::string("not_found: device missing (cuda:3)"));

  avant::Status status = avant::fail(avant::ErrorCode::invalid_argument, "bad quota");
  AVANT_CHECK(!status.has_value());
  AVANT_CHECK_EQ(avant::format(status.error()), std::string("invalid_argument: bad quota"));

  AVANT_CHECK_EQ(avant::to_string(avant::ErrorCode::resource_exhausted),
                 std::string_view("resource_exhausted"));
  AVANT_CHECK_EQ(avant::to_string(avant::ErrorCode::unavailable), std::string_view("unavailable"));
}
