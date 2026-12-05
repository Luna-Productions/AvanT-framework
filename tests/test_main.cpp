// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

#include "avant/core/status.hpp"
#include "avant/core/time.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/scheduler/planner.hpp"
#include "avant/version.hpp"

namespace {

int failures = 0;

void expect(bool condition, std::string_view message) {
  if (!condition) {
    ++failures;
    std::cerr << "FAIL: " << message << "\n";
  }
}

void test_status() {
  const avant::Status ok;
  expect(ok.ok(), "default Status is ok");
  expect(ok.to_string() == "ok", "ok Status formats as ok");

  const avant::Status error(avant::StatusCode::invalid_argument, "bad input");
  expect(!error.ok(), "error Status is not ok");
  expect(error.code() == avant::StatusCode::invalid_argument,
         "error keeps its code");
  expect(error.to_string() == "invalid_argument: bad input",
         "error formats code and message");
}

void test_time() {
  const std::string timestamp = avant::utc_now_iso8601();
  expect(timestamp.size() == 20, "UTC timestamp has the expected length");
  expect(timestamp[4] == '-' && timestamp[7] == '-' && timestamp[10] == 'T',
         "UTC timestamp uses the RFC 3339 date and time separators");
  expect(timestamp.back() == 'Z', "UTC timestamp ends with Z");
}

void test_cpu_and_capabilities() {
  auto cpu = avant::discover_cpu();
  expect(cpu.ok(), "CPU discovery succeeds on the test host");
  if (!cpu.ok()) {
    return;
  }
  expect(cpu.value().logical_cores > 0, "CPU reports at least one core");
  expect(!cpu.value().architecture.empty(), "CPU reports an architecture");
  expect(cpu.value().host_memory.total_bytes > 0,
         "CPU reports host memory capacity");
  expect(cpu.value().host_memory.available_bytes <=
             cpu.value().host_memory.total_bytes,
         "available memory does not exceed total memory");

  auto report = avant::discover_capabilities();
  expect(report.ok(), "capability discovery succeeds");
  if (!report.ok()) {
    return;
  }
  expect(report.value().schema == avant::kCapabilitiesSchema,
         "capability report uses the versioned schema");
  expect(report.value().backends.size() >= 2,
         "capability report names CPU and GPU status");
  const std::string json = avant::to_json(report.value());
  expect(json.find("\"avant.capabilities/v1\"") != std::string::npos,
         "JSON contains the capability schema");
  expect(json.find("\"gpu\"") != std::string::npos,
         "JSON names the unavailable GPU backend");
  expect(json.find("\"available\": false") != std::string::npos,
         "JSON does not claim an unavailable backend");
  expect(json.find("VRAM") != std::string::npos,
         "JSON explains the VRAM boundary");
}

void test_plan() {
  auto cpu = avant::discover_cpu();
  expect(cpu.ok(), "CPU discovery succeeds for planning");
  if (!cpu.ok()) {
    return;
  }

  avant::ResourceRequest feasible;
  feasible.cpu_cores = 1;
  feasible.ram_bytes = 4096;
  auto decision = avant::plan(feasible, cpu.value());
  expect(decision.ok(), "small CPU plan is accepted");
  if (decision.ok()) {
    expect(decision.value().feasible, "small CPU plan is feasible");
    expect(decision.value().selected_device == "cpu:0",
           "small CPU plan selects cpu:0");
    const std::string json = avant::to_json(feasible, decision.value());
    expect(json.find("\"avant.plan/v1\"") != std::string::npos,
           "plan JSON contains the plan schema");
    expect(json.find("\"feasible\": true") != std::string::npos,
           "plan JSON reports feasibility");
  }

  avant::ResourceRequest oversized;
  oversized.cpu_cores = 1;
  oversized.ram_bytes = UINT64_MAX / 2;
  auto rejected = avant::plan(oversized, cpu.value());
  expect(rejected.ok(), "oversized plan is a valid decision");
  if (rejected.ok()) {
    expect(!rejected.value().feasible, "oversized RAM is infeasible");
    expect(!rejected.value().reasons.empty(), "infeasible plan explains why");
  }

  avant::ResourceRequest gpu;
  gpu.cpu_cores = 1;
  gpu.ram_bytes = 4096;
  gpu.gpu_count = 1;
  gpu.vram_bytes = 1024;
  auto gpu_decision = avant::plan(gpu, cpu.value());
  expect(gpu_decision.ok(), "GPU request is a valid decision");
  if (gpu_decision.ok()) {
    expect(!gpu_decision.value().feasible,
           "GPU request is infeasible in this build");
    expect(gpu_decision.value().reasons.front().find("GPU") !=
               std::string::npos,
           "GPU rejection explains the missing backend");
  }

  avant::ResourceRequest invalid;
  invalid.cpu_cores = 0;
  invalid.ram_bytes = 4096;
  auto invalid_decision = avant::plan(invalid, cpu.value());
  expect(!invalid_decision.ok(), "zero CPU cores is invalid");
  if (!invalid_decision.ok()) {
    expect(invalid_decision.status().code() ==
               avant::StatusCode::invalid_argument,
           "zero CPU cores reports invalid_argument");
  }
}

}  // namespace

int main() {
  test_status();
  test_time();
  test_cpu_and_capabilities();
  test_plan();

  if (failures != 0) {
    std::cerr << failures << " test(s) failed\n";
    return 1;
  }
  std::cout << "all AvanT foundation tests passed\n";
  return 0;
}
