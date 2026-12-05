// Copyright 2026 Neko AI
// SPDX-License-Identifier: Apache-2.0
#include "test_harness.hpp"

#include <string>

#include "avant/report.hpp"

namespace {

avant::Report make_report() {
  avant::Report report;
  report.avant_version = "0.1.0";
  report.release_stage = "foundation";
  report.build = "gcc \"quoted\" \\ back\nnewline";
  report.generated_at_utc = "2026-12-05T00:00:00Z";
  report.host.cpu.model = "AvanT\x01 CPU";
  report.host.discovery = avant::Maturity::partial;
  report.host.notes = "test fixture";
  report.boundaries = {"no synthetic capacity"};
  return report;
}

}  // namespace

AVANT_TEST("report.json_escaping") {
  const std::string json = avant::to_json(make_report());

  AVANT_CHECK(json.find("\\\"quoted\\\"") != std::string::npos);
  AVANT_CHECK(json.find("\\\\ back") != std::string::npos);
  AVANT_CHECK(json.find("\\nnewline") != std::string::npos);
  AVANT_CHECK(json.find("AvanT\\u0001 CPU") != std::string::npos);
  AVANT_CHECK(json.find("\"schema_version\": \"1\"") != std::string::npos);
  AVANT_CHECK(json.find("\"logical_devices\": []") != std::string::npos);
  AVANT_CHECK(json.find("\"boundaries\": [") != std::string::npos);

  for (const char character : json) {
    AVANT_CHECK(static_cast<unsigned char>(character) >= 0x20U || character == '\n');
  }
}

AVANT_TEST("report.text_sections") {
  const std::string text = avant::to_text(make_report());
  AVANT_CHECK(text.find("AvanT 0.1.0 (foundation)") != std::string::npos);
  AVANT_CHECK(text.find("HOST") != std::string::npos);
  AVANT_CHECK(text.find("BACKENDS") != std::string::npos);
  AVANT_CHECK(text.find("CAPABILITIES") != std::string::npos);
  AVANT_CHECK(text.find("BOUNDARIES") != std::string::npos);
  AVANT_CHECK(text.find("no synthetic capacity") != std::string::npos);
}
