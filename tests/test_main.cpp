// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

#include "avant/core/status.hpp"
#include "avant/core/time.hpp"
#include "avant/fabric/fabric.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/runtime/execution.hpp"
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

void test_fabric() {
  auto fabric = avant::discover_fabric();
  expect(fabric.ok(), "fabric discovery succeeds");
  if (!fabric.ok()) {
    return;
  }

  const auto& report = fabric.value();
  expect(report.schema == avant::kFabricSchema,
         "fabric report uses the versioned schema");
  expect(report.compute_pools.size() >= 2,
         "fabric names CPU and accelerator compute pools");
  expect(report.memory_pools.size() >= 2,
         "fabric names host and device memory pools");

  const avant::ComputePool* cpu_pool = nullptr;
  const avant::ComputePool* accelerator_pool = nullptr;
  for (const auto& pool : report.compute_pools) {
    if (pool.id == "cpu-ai") {
      cpu_pool = &pool;
    }
    if (pool.id == "accelerator-ai") {
      accelerator_pool = &pool;
    }
  }
  expect(cpu_pool != nullptr, "fabric reports the CPU AI pool");
  expect(accelerator_pool != nullptr,
         "fabric explicitly reports the accelerator pool");
  if (cpu_pool != nullptr) {
    expect(cpu_pool->available, "CPU AI pool is available");
    expect(cpu_pool->source == "physical",
           "CPU AI pool names physical provenance");
    expect(cpu_pool->physical_source == "cpu",
           "CPU AI pool names its physical source");
    expect(cpu_pool->total_units == report.cpu.logical_cores,
           "CPU AI pool does not exceed measured logical cores");
    expect(cpu_pool->available_units <= cpu_pool->total_units,
           "CPU AI availability does not exceed total");
  }
  if (accelerator_pool != nullptr) {
    expect(!accelerator_pool->available,
           "accelerator pool is unavailable without a backend");
    expect(accelerator_pool->total_units == 0,
           "accelerator pool reports zero capacity without a backend");
  }

  const avant::MemoryPool* host_memory = nullptr;
  const avant::MemoryPool* device_memory = nullptr;
  for (const auto& pool : report.memory_pools) {
    if (pool.id == "host-ai-memory") {
      host_memory = &pool;
    }
    if (pool.id == "device-ai-memory") {
      device_memory = &pool;
    }
  }
  expect(host_memory != nullptr, "fabric reports host-backed AI memory");
  expect(device_memory != nullptr, "fabric reports the device-memory pool");
  if (host_memory != nullptr) {
    expect(host_memory->domain == "host_ram",
           "host AI memory names the host_ram domain");
    expect(host_memory->total_bytes == report.cpu.host_memory.total_bytes,
           "host AI memory does not exceed measured host RAM");
  }
  if (device_memory != nullptr) {
    expect(!device_memory->available,
           "device memory is unavailable without a backend");
    expect(device_memory->total_bytes == 0,
           "device memory is not emulated with host RAM");
  }

  expect(!report.distributed_execution,
         "fabric does not claim distributed execution");
  expect(!report.reservations, "fabric does not claim reservations");
  expect(!report.cancellation, "fabric does not claim cancellation");

  const std::string json = avant::to_json(report);
  expect(json.find("\"avant.fabric/v1\"") != std::string::npos,
         "fabric JSON contains the versioned schema");
  expect(json.find("\"host_ram\"") != std::string::npos,
         "fabric JSON names the host memory domain");
  expect(json.find("\"device_memory\"") != std::string::npos,
         "fabric JSON names the device memory domain");
  expect(json.find("\"pytorch\"") != std::string::npos,
         "fabric JSON names the proposed PyTorch adapter");
}

void test_runtime() {
  auto runtime = avant::Runtime::create();
  expect(runtime.ok(), "runtime initializes from measured capabilities");
  if (!runtime.ok()) {
    return;
  }

  avant::CpuExecutionRequest request;
  request.matrix_size = 32;
  request.threads = 1;
  request.ram_bytes = 1024 * 1024;

  auto first = runtime.value().execute(request);
  expect(first.ok(), "small CPU execution succeeds");
  if (first.ok()) {
    expect(first.value().succeeded, "execution report marks success");
    expect(first.value().schema == avant::kExecutionSchema,
           "execution report uses the versioned schema");
    expect(first.value().checksum != 0, "execution produces a checksum");
    expect(first.value().wall_time_us > 0, "execution reports wall time");
    const std::string json = avant::to_json(first.value());
    expect(json.find("\"avant.execution/v1\"") != std::string::npos,
           "execution JSON contains the schema");
    expect(json.find("\"checksum\"") != std::string::npos,
           "execution JSON contains the checksum");
  }

  auto second = runtime.value().execute(request);
  expect(second.ok(), "repeated CPU execution succeeds");
  if (first.ok() && second.ok()) {
    expect(first.value().checksum == second.value().checksum,
           "CPU execution is deterministic");
  }

  avant::CpuExecutionRequest too_many = request;
  too_many.threads = runtime.value().capabilities().logical_cores + 1;
  auto rejected = runtime.value().execute(too_many);
  expect(!rejected.ok(), "execution rejects more threads than logical cores");
  if (!rejected.ok()) {
    expect(rejected.status().code() == avant::StatusCode::resource_exhausted,
           "thread over-request reports resource_exhausted");
  }

  avant::CpuExecutionRequest too_little_ram = request;
  too_little_ram.ram_bytes = 1;
  auto ram_rejected = runtime.value().execute(too_little_ram);
  expect(!ram_rejected.ok(), "execution rejects an undersized RAM request");
  if (!ram_rejected.ok()) {
    expect(ram_rejected.status().code() == avant::StatusCode::resource_exhausted,
           "RAM under-request reports resource_exhausted");
  }

  avant::CpuExecutionRequest unsupported = request;
  unsupported.workload = "gpu-matmul";
  auto unsupported_result = runtime.value().execute(unsupported);
  expect(!unsupported_result.ok(), "execution rejects an unknown workload");
  if (!unsupported_result.ok()) {
    expect(unsupported_result.status().code() == avant::StatusCode::unsupported,
           "unknown workload reports unsupported");
  }

  runtime.value().shutdown();
  auto stopped = runtime.value().execute(request);
  expect(!stopped.ok(), "execution fails after shutdown");
  if (!stopped.ok()) {
    expect(stopped.status().code() == avant::StatusCode::unavailable,
           "shutdown reports unavailable");
  }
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
    expect(json.find("\"workload\": \"cpu-matmul\"") != std::string::npos,
           "plan JSON reports the workload");
    expect(json.find("\"framework\": \"native-cli\"") != std::string::npos,
           "plan JSON reports the framework");
    expect(decision.value().selected_backend == "cpu-matmul",
           "small CPU plan selects the cpu-matmul backend");
  }

  avant::ResourceRequest unsupported_workload;
  unsupported_workload.cpu_cores = 1;
  unsupported_workload.ram_bytes = 4096;
  unsupported_workload.workload = "pytorch-training";
  auto workload_decision = avant::plan(unsupported_workload, cpu.value());
  expect(workload_decision.ok(), "unsupported workload is a valid decision");
  if (workload_decision.ok()) {
    expect(!workload_decision.value().feasible,
           "unsupported workload is infeasible");
    expect(workload_decision.value().reasons.front().find("not implemented") !=
               std::string::npos,
           "unsupported workload explains the missing implementation");
  }

  avant::ResourceRequest unsupported_framework;
  unsupported_framework.cpu_cores = 1;
  unsupported_framework.ram_bytes = 4096;
  unsupported_framework.framework = "pytorch";
  auto framework_decision = avant::plan(unsupported_framework, cpu.value());
  expect(framework_decision.ok(), "unsupported framework is a valid decision");
  if (framework_decision.ok()) {
    expect(!framework_decision.value().feasible,
           "unsupported framework is infeasible");
    expect(framework_decision.value().reasons.front().find("no adapter") !=
               std::string::npos,
           "unsupported framework explains the missing adapter");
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
  test_fabric();
  test_runtime();
  test_plan();

  if (failures != 0) {
    std::cerr << failures << " test(s) failed\n";
    return 1;
  }
  std::cout << "all AvanT foundation tests passed\n";
  return 0;
}
