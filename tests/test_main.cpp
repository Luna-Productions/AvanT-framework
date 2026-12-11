// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <limits>
#include "avant/core/stop.hpp"
#include <string>
#include <string_view>
#include <thread>

#include "avant/ahr/machine.hpp"
#ifdef AVANT_HAS_CAPI
#include "avant/capi/avant.h"
#endif
#include "avant/compute/graph.hpp"
#include "avant/compute/operations.hpp"
#include "avant/compute/tensor.hpp"
#include "avant/construction/construction.hpp"
#include "avant/core/json.hpp"
#include "avant/core/status.hpp"
#include "avant/core/time.hpp"
#include "avant/device/device.hpp"
#include "avant/evolution/evolution.hpp"
#include "avant/fabric/fabric.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/hardware/cgroup.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/hardware/gpu.hpp"
#include "avant/memory/host_memory.hpp"
#include "avant/runtime/execution.hpp"
#include "avant/runtime/reservation.hpp"
#include "avant/scheduler/planner.hpp"
#include "avant/scheduler/registry.hpp"
#include "avant/scheduler/request.hpp"
#include "avant/version.hpp"

namespace {
int failures = 0;
void expect(bool condition, std::string_view message) {
  if (!condition) {
    ++failures;
    std::cerr << "FAIL: " << message << "\n";
  }
}

void test_status_and_time() {
  const avant::Status ok;
  expect(ok.ok() && ok.to_string() == "ok", "default Status is ok");
  const avant::Status error(avant::StatusCode::invalid_argument, "bad input");
  expect(!error.ok(), "error Status is not ok");
  expect(error.to_string() == "invalid_argument: bad input",
         "error formats code and message");
  const std::string timestamp = avant::utc_now_iso8601();
  expect(timestamp.size() == 20 && timestamp[4] == '-' && timestamp[7] == '-' &&
             timestamp[10] == 'T' && timestamp.back() == 'Z',
         "UTC timestamp uses RFC 3339 form");
}

void test_json() {
  auto parsed = avant::json::parse(
      R"({"schema":"avant.request/v1","n":42,"unknown":{"x":[1,2]},"text":"a\nb\u0041"})");
  expect(parsed.ok(), "valid JSON parses");
  if (parsed.ok()) {
    expect(parsed.value().find("unknown") != nullptr,
           "unknown additive members are retained");
    const auto* text = parsed.value().find("text");
    expect(text != nullptr && text->string == "a\nbA",
           "JSON decodes escapes and unicode");
  }
  expect(!avant::json::parse("{\"a\":1,}").ok(), "trailing comma is rejected");
  expect(!avant::json::parse("{\"a\":\"\x01\"}").ok(),
         "raw control characters are rejected");
  expect(avant::json::escape("\"\\\b\f\n\r\t\x01") ==
             "\\\"\\\\\\b\\f\\n\\r\\t\\u0001",
         "shared JSON escaping covers control characters");
  for (const std::string_view number : {"0", "-0", "1", "-1", "1.5",
                                         "1e2", "-1.2e-3"}) {
    const auto parsed_number = avant::json::parse(number);
    expect(parsed_number.ok(),
           "valid JSON number is accepted: " + std::string(number));
  }
  for (const std::string_view number : {"01", "-01", "1.", ".5", "1e",
                                         "1e+", "+1", "1e309"}) {
    expect(!avant::json::parse(number).ok(),
           "invalid JSON number is rejected: " + std::string(number));
  }
  expect(!avant::json::parse(R"({"a":1,"a":2})").ok(),
         "duplicate object keys are rejected");
  const auto emoji = avant::json::parse(R"({"emoji":"\uD83D\uDE00"})");
  expect(emoji.ok(), "surrogate pair unicode escape parses");
  if (emoji.ok()) {
    const auto* value = emoji.value().find("emoji");
    expect(value != nullptr && value->string == "\xF0\x9F\x98\x80",
           "surrogate pair is encoded as UTF-8");
  }
  expect(!avant::json::parse(R"({"emoji":"\uD83D"})").ok(),
         "lone high surrogate is rejected");
  expect(!avant::json::parse(R"({"emoji":"\uDE00"})").ok(),
         "lone low surrogate is rejected");
  expect(!avant::json::parse(R"({"emoji":"\uD83Dx"})").ok(),
         "high surrogate without low surrogate is rejected");
}

void test_cgroup_parsing() {
  const auto layout = avant::parse_cgroup_layout(
      "0::/user.slice/container\n",
      "30 23 0:26 / /sys/fs/cgroup rw - cgroup2 cgroup rw\n");
  expect(layout.version == "v2", "cgroup v2 layout is detected");
  expect(layout.v2_path == "/sys/fs/cgroup/user.slice/container",
         "cgroup v2 path is resolved");

  const auto half = avant::parse_cpu_max("50000 100000", "cgroup-v2:cpu.max");
  expect(half.found && half.limited && half.effective_cores == 0.5,
         "50000/100000 is represented as 0.5 cores");
  const auto unlimited = avant::parse_cpu_max("max 100000", "v2");
  expect(unlimited.found && !unlimited.limited, "max quota is unlimited");
  const auto v1_half = avant::parse_cpu_cfs("50000", "100000", "v1");
  expect(v1_half.limited && v1_half.effective_cores == 0.5,
         "cgroup v1 fractional quota is parsed");
  const auto v1_unlimited = avant::parse_cpu_cfs("-1", "100000", "v1");
  expect(v1_unlimited.found && !v1_unlimited.limited,
         "cgroup v1 -1 quota is unlimited");
  const auto zero = avant::parse_cpu_max("0 100000", "v2");
  expect(zero.found && zero.limited && zero.effective_cores == 0.0,
         "cgroup v2 zero quota is a zero limit");
  const auto v1_zero = avant::parse_cpu_cfs("0", "100000", "v1");
  expect(v1_zero.found && v1_zero.limited && v1_zero.effective_cores == 0.0,
         "cgroup v1 zero quota is a zero limit");
  const auto cpus = avant::parse_cpu_list("0-1,4,6-7");
  expect(cpus.has_value() && *cpus == 5, "cpuset ranges are counted");
  expect(!avant::parse_cpu_list("4-2").has_value(),
         "reversed cpuset ranges are rejected");

  const auto memory = avant::parse_memory_max("1073741824", "268435456", "v2");
  expect(memory.limited && memory.limit_bytes == 1073741824,
         "memory.max is parsed");
  expect(memory.usage_known && memory.usage_bytes == 268435456,
         "memory.current is parsed");
  const auto unlimited_memory = avant::parse_memory_max("max", "1024", "v2");
  expect(unlimited_memory.found && !unlimited_memory.limited,
         "memory max is unlimited");
  const auto v1_memory =
      avant::parse_memory_v1("9223372036854771712", "1024", "v1");
  expect(v1_memory.found && !v1_memory.limited,
         "near-2^63 v1 memory limit is unlimited");

  const auto layout_v1 = avant::parse_cgroup_layout(
      "12:cpu,cpuacct:/docker/abc\n11:memory:/docker/abc\n10:cpuset:/docker/abc\n",
      "30 23 0:26 /docker/abc /sys/fs/cgroup/cpu,cpuacct rw - cgroup cgroup rw,cpu,cpuacct\n"
      "31 23 0:27 /docker/abc /sys/fs/cgroup/memory rw - cgroup cgroup rw,memory\n"
      "32 23 0:28 /docker/abc /sys/fs/cgroup/cpuset rw - cgroup cgroup rw,cpuset\n");
  expect(layout_v1.version == "v1", "cgroup v1 layout is detected");
  expect(layout_v1.v1_cpu_path == "/sys/fs/cgroup/cpu,cpuacct",
         "cgroup v1 cpu path is resolved");
  expect(layout_v1.v1_memory_path == "/sys/fs/cgroup/memory",
         "cgroup v1 memory path is resolved");
}

void test_cpu_and_capabilities() {
  auto cpu = avant::discover_cpu();
  expect(cpu.ok(), "CPU discovery succeeds");
  if (!cpu.ok()) {
    return;
  }
  const auto& info = cpu.value();
  expect(info.logical_cores > 0 && info.affinity_cores > 0,
         "CPU reports logical and affinity capacity");
  expect(info.effective_cores > 0.0 &&
             info.effective_cores <= static_cast<double>(info.logical_cores),
         "effective CPU is positive and bounded by logical CPU");
  expect(!info.architecture.empty() && !info.cpu_limit_source.empty(),
         "CPU reports architecture and limit provenance");
  expect(!info.feature_source.empty(),
         "CPU feature discovery records its provenance");
#if defined(__x86_64__) || defined(__i386__)
  expect(avant::has_cpu_feature(info, "sse2"),
         "x86 CPU discovery reports SSE2");
#endif
  expect(info.host_memory.total_known &&
             info.host_memory.total_bytes > 0,
         "host memory total is known");
  expect(info.host_memory.effective_total_bytes <= info.host_memory.total_bytes,
         "effective memory does not exceed host memory");
  expect(info.host_memory.effective_available_bytes <=
             info.host_memory.effective_total_bytes,
         "effective available memory is bounded");
  expect(!info.host_memory.limit_source.empty(),
         "memory reports limit provenance");

  auto report = avant::discover_capabilities();
  expect(report.ok(), "capability discovery succeeds");
  if (!report.ok()) {
    return;
  }
  expect(report.value().schema == avant::kCapabilitiesSchema,
         "capability report uses the versioned schema");
  const std::string json = avant::to_json(report.value());
  expect(json.find("\"avant.capabilities/v1\"") != std::string::npos,
         "capability JSON contains the schema");
  expect(json.find("\"effective_cpu_cores\"") != std::string::npos,
         "capability JSON exposes effective CPU");
  expect(json.find("\"effective_available_bytes\"") != std::string::npos,
         "capability JSON exposes effective memory");
  expect(json.find("\"features\"") != std::string::npos &&
             json.find("\"feature_source\"") != std::string::npos,
         "capability JSON exposes CPU features and provenance");
  expect(json.find("\"available\": false") != std::string::npos,
         "capability JSON does not claim an unavailable backend");
  expect(json.find("VRAM") != std::string::npos,
         "capability JSON explains the VRAM boundary");
  expect(json.find("\"gpus\"") != std::string::npos &&
             json.find("avant.hardware-gpu/v1") != std::string::npos,
         "capability JSON includes the physical GPU report");
  expect(avant::json::parse(json).ok(),
         "capability JSON with the GPU report parses");
}

void test_physical_gpu_discovery() {
#if defined(__linux__)
  namespace fs = std::filesystem;
  const fs::path root =
      fs::temp_directory_path() / "avant-gpu-discovery-test";
  std::error_code error;
  fs::remove_all(root, error);
  const fs::path device = root / "bus" / "pci" / "devices" / "0000:01:00.0";
  fs::create_directories(device, error);
  expect(!error, "temporary sysfs device directory is created");
  auto write = [&](const fs::path& path, std::string_view text) {
    std::ofstream file(path);
    file << text;
  };
  write(device / "vendor", "0x10de\n");
  write(device / "device", "0x2684\n");
  write(device / "class", "0x030000\n");
  write(device / "mem_info_vram_total", "8589934592\n");

  auto report = avant::discover_gpus_at(root.string());
  expect(report.ok(), "physical GPU discovery parses a sysfs tree");
  if (report.ok()) {
    expect(report.value().physical_gpus.size() == 1,
           "one physical display controller is discovered");
    const auto& gpu = report.value().physical_gpus.front();
    expect(gpu.id == "gpu:pci:0000:01:00.0",
           "GPU id uses the PCI address");
    expect(gpu.vendor_id == "0x10de" && gpu.device_id == "0x2684",
           "GPU vendor and device identifiers are preserved");
    expect(gpu.vram_known && gpu.vram_bytes == 8589934592ull,
           "driver-exposed VRAM is reported separately");
    expect(gpu.provenance == "physical",
           "discovered GPU keeps physical provenance");
    const std::string json = avant::to_json(report.value());
    expect(avant::json::parse(json).ok(), "GPU report JSON parses");
    expect(json.find("\"executable\": false") != std::string::npos,
           "GPU discovery never claims an execution backend");
  }

  fs::remove_all(root, error);
  auto empty = avant::discover_gpus_at(root.string());
  expect(!empty.ok() || empty.value().physical_gpus.empty(),
         "a missing sysfs tree is not turned into a fake GPU");
#else
  auto report = avant::discover_gpus();
  expect(report.ok() && report.value().physical_gpus.empty(),
         "non-Linux GPU discovery reports no synthetic device");
#endif
}

void test_fabric() {
  auto fabric = avant::discover_fabric();
  expect(fabric.ok(), "fabric discovery succeeds");
  if (!fabric.ok()) {
    return;
  }
  const auto& report = fabric.value();
  expect(report.schema == avant::kFabricSchema,
         "fabric uses the versioned schema");
  expect(report.compute_pools.size() >= 2, "fabric names CPU and accelerator");
  expect(report.memory_pools.size() >= 5, "fabric names every memory domain");
  const avant::ComputePool* cpu_pool = nullptr;
  const avant::ComputePool* accelerator_pool = nullptr;
  for (const auto& pool : report.compute_pools) {
    if (pool.id == "cpu-ai") {
      cpu_pool = &pool;
    } else if (pool.id == "accelerator-ai") {
      accelerator_pool = &pool;
    }
  }
  expect(cpu_pool != nullptr && cpu_pool->available &&
             cpu_pool->total_units == report.cpu.logical_cores &&
             cpu_pool->effective_units == report.cpu.effective_cores,
         "CPU pool exposes measured and effective capacity");
  expect(accelerator_pool != nullptr && !accelerator_pool->available &&
             accelerator_pool->total_units == 0,
         "accelerator pool stays unavailable with zero capacity");
  for (const auto& pool : report.memory_pools) {
    if (pool.domain == "device_memory" || pool.domain == "pinned_host" ||
        pool.domain == "unified_memory" || pool.domain == "peer_memory") {
      expect(!pool.available && pool.total_bytes == 0,
             "unimplemented memory domain is unavailable");
    }
    if (pool.id == "host-ai-memory") {
      expect(pool.domain == "host_ram" &&
                 pool.total_bytes == report.cpu.host_memory.total_bytes &&
                 pool.available_bytes ==
                     report.cpu.host_memory.effective_available_bytes,
             "host pool keeps physical total and effective availability");
    }
  }
  expect(!report.distributed_execution,
         "fabric does not claim distributed execution");
  expect(report.reservations && report.cancellation,
         "fabric reports process-local reservations and cancellation");
  const std::string json = avant::to_json(report);
  expect(json.find("\"avant.fabric/v1\"") != std::string::npos,
         "fabric JSON contains the schema");
  expect(json.find("\"reservation_scope\": \"process-local\"") !=
             std::string::npos,
         "fabric JSON states the reservation scope");
  expect(json.find("\"device_memory\"") != std::string::npos,
         "fabric JSON names device memory");
}

void test_artificial_hardware() {
  auto baseline = avant::discover_fabric();
  expect(baseline.ok(), "baseline fabric discovery succeeds");
  if (!baseline.ok()) {
    return;
  }
  std::uint64_t baseline_cpu_available = 0;
  for (const auto& pool : baseline.value().compute_pools) {
    if (pool.id == "cpu-ai") {
      baseline_cpu_available = pool.available_units;
    }
  }

  const auto definition = avant::parse_hardware_definition(R"({
    "schema": "avant.hardware/v1",
    "pools": [
      {"id": "cpu-small", "kind": "cpu", "parent": "cpu-ai", "units": 1},
      {"id": "mem-small", "kind": "host_memory", "parent": "host-ai-memory",
       "bytes": 1048576},
      {"id": "sim-accelerator", "kind": "accelerator",
       "source": "simulated", "units": 4},
      {"id": "sim-vram", "kind": "device_memory",
       "source": "simulated", "bytes": 1073741824}
    ]
  })");
  expect(definition.ok(), "hardware definition parses");
  if (!definition.ok()) {
    return;
  }
  auto created = avant::create_fabric(definition.value());
  expect(created.ok(), "artificial hardware creation succeeds");
  if (!created.ok()) {
    return;
  }
  const auto& report = created.value();
  expect(report.definition_schema == avant::kHardwareDefinitionSchema,
         "created fabric records the applied definition schema");

  const auto find_compute = [](const avant::FabricReport& fabric,
                               std::string_view id) {
    for (const auto& pool : fabric.compute_pools) {
      if (pool.id == id) {
        return &pool;
      }
    }
    return static_cast<const avant::ComputePool*>(nullptr);
  };
  const auto find_memory = [](const avant::FabricReport& fabric,
                              std::string_view id) {
    for (const auto& pool : fabric.memory_pools) {
      if (pool.id == id) {
        return &pool;
      }
    }
    return static_cast<const avant::MemoryPool*>(nullptr);
  };

  const auto* cpu_parent = find_compute(report, "cpu-ai");
  const auto* cpu_slice = find_compute(report, "cpu-small");
  expect(cpu_parent != nullptr && cpu_slice != nullptr,
         "created CPU slice and parent exist");
  if (cpu_parent != nullptr && cpu_slice != nullptr) {
    expect(cpu_slice->artificial && cpu_slice->available &&
               cpu_slice->parent_id == "cpu-ai" &&
               cpu_slice->source == "physical" &&
               cpu_slice->total_units == 1 &&
               cpu_slice->available_units == 1,
           "CPU slice is marked artificial and bounded by cpu-ai");
    expect(cpu_parent->available_units + cpu_slice->available_units ==
               baseline_cpu_available,
           "CPU slice partitions parent availability instead of adding it");
  }

  const auto* memory_slice = find_memory(report, "mem-small");
  expect(memory_slice != nullptr && memory_slice->artificial &&
             memory_slice->available && memory_slice->parent_id ==
                                             "host-ai-memory" &&
             memory_slice->total_bytes == 1048576,
         "host-memory slice is marked artificial and host-backed");

  const auto* simulated_compute = find_compute(report, "sim-accelerator");
  expect(simulated_compute != nullptr && simulated_compute->artificial &&
             simulated_compute->source == "simulated" &&
             simulated_compute->declared_units == 4 &&
             simulated_compute->total_units == 0 &&
             simulated_compute->available_units == 0 &&
             !simulated_compute->available,
         "simulated accelerator declares units but stays unavailable");

  const auto* simulated_memory = find_memory(report, "sim-vram");
  expect(simulated_memory != nullptr && simulated_memory->artificial &&
             simulated_memory->source == "simulated" &&
             simulated_memory->declared_bytes == 1073741824 &&
             simulated_memory->total_bytes == 0 &&
             !simulated_memory->available,
         "simulated device memory declares bytes but stays unavailable");

  const std::string json = avant::to_json(report);
  expect(json.find("\"definition\": {") != std::string::npos,
         "created fabric JSON records the applied definition");
  expect(json.find("\"artificial\": true") != std::string::npos,
         "created fabric JSON marks artificial pools");
  expect(json.find("\"declared_units\": 4") != std::string::npos,
         "created fabric JSON exposes declared simulated units");

  expect(!avant::parse_hardware_definition(
              R"({"schema":"avant.hardware/v1","pools":[]})")
              .ok(),
         "empty hardware definition is rejected");
  expect(!avant::parse_hardware_definition(
              R"({"schema":"avant.hardware/v2","pools":[{"id":"a","kind":"cpu","units":1}]})")
              .ok(),
         "wrong hardware definition schema is rejected");
  expect(!avant::parse_hardware_definition(
              R"({"schema":"avant.hardware/v1","pools":[{"id":"a","kind":"cpu","units":1},{"id":"a","kind":"cpu","units":1}]})")
              .ok(),
         "duplicate hardware pool ids are rejected");
  auto builtin = avant::parse_hardware_definition(
      R"({"schema":"avant.hardware/v1","pools":[{"id":"cpu-ai","kind":"cpu","units":1}]})");
  expect(builtin.ok(), "builtin-id definition parses before capacity validation");
  if (builtin.ok()) {
    auto rejected = avant::create_fabric(builtin.value());
    expect(!rejected.ok() &&
               rejected.status().code() == avant::StatusCode::invalid_argument,
           "builtin pool id cannot be redefined");
  }
  auto overcommit = avant::parse_hardware_definition(
      R"({"schema":"avant.hardware/v1","pools":[{"id":"too-many","kind":"cpu","units":4294967295}]})");
  expect(overcommit.ok(), "overcommit definition parses before capacity validation");
  if (overcommit.ok()) {
    auto rejected = avant::create_fabric(overcommit.value());
    expect(!rejected.ok() &&
               rejected.status().code() == avant::StatusCode::resource_exhausted,
           "CPU overcommit is rejected as resource_exhausted");
  }
  auto physical_simulated = avant::parse_hardware_definition(
      R"({"schema":"avant.hardware/v1","pools":[{"id":"sim","kind":"accelerator","source":"physical","units":1}]})");
  expect(physical_simulated.ok(), "source validation happens at creation");
  if (physical_simulated.ok()) {
    auto rejected = avant::create_fabric(physical_simulated.value());
    expect(!rejected.ok() &&
               rejected.status().code() == avant::StatusCode::invalid_argument,
           "simulated accelerator cannot claim physical source");
  }
  auto unknown_kind = avant::parse_hardware_definition(
      R"({"schema":"avant.hardware/v1","pools":[{"id":"mystery","kind":"mystery","units":1}]})");
  expect(unknown_kind.ok(), "unknown kind parses before semantic validation");
  if (unknown_kind.ok()) {
    auto rejected = avant::create_fabric(unknown_kind.value());
    expect(!rejected.ok() &&
               rejected.status().code() == avant::StatusCode::invalid_argument,
           "unknown hardware kind is rejected");
  }
}

void test_memory_engine() {
  auto engine = avant::HostMemoryEngine::create(1024 * 1024);
  expect(engine.ok(), "host memory engine initializes");
  if (!engine.ok()) {
    return;
  }
  auto first = engine.value().allocate(1024, 64);
  expect(first.ok(), "aligned host allocation succeeds");
  if (!first.ok()) {
    return;
  }
  expect(reinterpret_cast<std::uintptr_t>(first.value().data()) % 64 == 0,
         "host allocation honors alignment");
  auto stats = engine.value().stats();
  expect(stats.current_bytes == 1024 && stats.peak_bytes == 1024,
         "allocation updates current and peak accounting");
  auto second = engine.value().allocate(2048, 128);
  expect(second.ok(), "second host allocation succeeds");
  stats = engine.value().stats();
  expect(stats.current_bytes == 3072 && stats.peak_bytes == 3072,
         "current and peak accounting sum allocations");
  first.value().reset();
  stats = engine.value().stats();
  expect(stats.current_bytes == 2048 && stats.peak_bytes == 3072,
         "release lowers current but preserves peak");
  auto moved = std::move(second.value());
  expect(moved.valid() && !second.value().valid(),
         "host allocation move transfers ownership");
  moved.reset();
  expect(engine.value().stats().current_bytes == 0,
         "all allocations release to zero");

  auto too_large = engine.value().allocate(2 * 1024 * 1024);
  expect(!too_large.ok(), "allocation beyond the limit is rejected");
  if (!too_large.ok()) {
    expect(too_large.status().code() == avant::StatusCode::resource_exhausted,
           "limit failure reports resource_exhausted");
  }
  expect(!engine.value().allocate(0).ok(), "zero allocation is rejected");
  expect(!engine.value().allocate(64, 3).ok(),
         "non-power-of-two alignment is rejected");
  auto big = engine.value().allocate(900 * 1024, 64);
  expect(big.ok(), "large allocation within the limit succeeds");
  expect(!engine.value().allocate(200 * 1024, 64).ok(),
         "conflicting allocation is rejected");
  big.value().reset();
  expect(engine.value().allocate(200 * 1024, 64).ok(),
         "allocation succeeds after release");
}

void test_reservations() {
  auto& book = avant::ReservationBook::process_wide();
  const auto baseline = book.snapshot();
  expect(std::string(avant::ReservationBook::scope()) == "process-local",
         "reservation scope is explicitly process-local");
  auto first = book.acquire(1.0, 1024, 2.0, 4096);
  expect(first.ok(), "first reservation succeeds");
  auto second = book.acquire(1.0, 1024, 2.0, 4096);
  expect(second.ok(), "second reservation succeeds within capacity");
  auto third = book.acquire(1.0, 1024, 2.0, 4096);
  expect(!third.ok(), "conflicting reservation is rejected");
  if (!third.ok()) {
    expect(third.status().code() == avant::StatusCode::resource_exhausted,
           "conflict reports resource_exhausted");
  }
  const auto during = book.snapshot();
  expect(during.reserved_cpu_cores == baseline.reserved_cpu_cores + 2.0 &&
             during.reserved_memory_bytes ==
                 baseline.reserved_memory_bytes + 2048,
         "reservation snapshot tracks CPU and memory");
  first.value().reset();
  auto after_release = book.acquire(1.0, 1024, 2.0, 4096);
  expect(after_release.ok(), "released capacity can be reserved again");
  second.value().reset();
  after_release.value().reset();
  const auto final = book.snapshot();
  expect(final.reserved_cpu_cores == baseline.reserved_cpu_cores &&
             final.reserved_memory_bytes == baseline.reserved_memory_bytes,
         "all reservations release");
}

void test_runtime() {
  auto runtime = avant::Runtime::create();
  expect(runtime.ok(), "runtime initializes from measured capabilities");
  if (!runtime.ok()) {
    return;
  }
  const auto baseline = avant::ReservationBook::process_wide().snapshot();
  avant::CpuExecutionRequest request;
  request.matrix_size = 32;
  request.threads = 1;
  request.ram_bytes = 1024 * 1024;
  auto first = runtime.value().execute(request);
  expect(first.ok(), "small CPU execution succeeds");
  if (first.ok()) {
    expect(first.value().succeeded &&
               first.value().state == avant::ExecutionState::completed,
           "execution reaches completed state");
    expect(first.value().schema == avant::kExecutionSchema,
           "execution uses the versioned schema");
    expect(first.value().checksum != 0 && first.value().wall_time_us > 0,
           "execution produces a checksum and timing");
    expect(first.value().reservation_acquired &&
               first.value().reservation_scope == "process-local",
           "execution acquires a process-local reservation");
    expect(first.value().memory_peak_bytes >= first.value().working_set_bytes,
           "execution reports host-memory peak accounting");
    const std::string json = avant::to_json(first.value());
    expect(json.find("\"avant.execution/v1\"") != std::string::npos,
           "execution JSON contains the schema");
    expect(json.find("\"state\": \"completed\"") != std::string::npos,
           "execution JSON contains lifecycle state");
    expect(json.find("\"scope\": \"process-local\"") != std::string::npos,
           "execution JSON contains reservation scope");
    expect(json.find("\"device_id\": \"cpu:0\"") != std::string::npos &&
               json.find("\"backend\": \"cpu-matmul\"") != std::string::npos,
           "execution JSON names the artificial device and backend");
    expect(json.find("\"device_kind\": \"cpu\"") != std::string::npos &&
               json.find("\"execution_class\": \"cpu\"") != std::string::npos,
           "execution JSON identifies the CPU execution class");
  }
  auto second = runtime.value().execute(request);
  expect(second.ok(), "repeated CPU execution succeeds");
  if (first.ok() && second.ok()) {
    expect(first.value().checksum == second.value().checksum,
           "CPU execution is deterministic");
  }
  auto too_many = request;
  too_many.threads = runtime.value().capabilities().logical_cores + 1;
  auto rejected = runtime.value().execute(too_many);
  expect(!rejected.ok(), "execution rejects too many threads");
  if (!rejected.ok()) {
    expect(rejected.status().code() == avant::StatusCode::resource_exhausted,
           "thread over-request reports resource_exhausted");
  }
  auto too_little_ram = request;
  too_little_ram.ram_bytes = 1;
  auto ram_rejected = runtime.value().execute(too_little_ram);
  expect(!ram_rejected.ok(), "execution rejects an undersized RAM request");
  auto unsupported = request;
  unsupported.workload = "gpu-matmul";
  auto unsupported_result = runtime.value().execute(unsupported);
  expect(!unsupported_result.ok(), "execution rejects an unknown workload");
  if (!unsupported_result.ok()) {
    expect(unsupported_result.status().code() == avant::StatusCode::unsupported,
           "unknown workload reports unsupported");
  }

  avant::CpuExecutionRequest timeout_request;
  timeout_request.matrix_size = 2048;
  timeout_request.threads = 1;
  timeout_request.timeout_ms = 1;
  auto timeout_result = runtime.value().execute(timeout_request);
  expect(timeout_result.ok(), "timeout produces a structured report");
  if (timeout_result.ok()) {
    expect(!timeout_result.value().succeeded &&
               timeout_result.value().timed_out &&
               timeout_result.value().state == avant::ExecutionState::timed_out &&
               timeout_result.value().termination_reason == "timeout",
           "timeout reaches the timed_out state with a reason");
    expect(timeout_result.value().reservation_acquired,
           "timeout report preserves reservation evidence");
  }

  avant::StopSource source;
  auto cancel_request = timeout_request;
  cancel_request.timeout_ms = 0;
  cancel_request.threads = 1;
  auto future = std::async(std::launch::async, [&] {
    return runtime.value().execute(cancel_request, source.get_token());
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  source.request_stop();
  auto cancelled = future.get();
  expect(cancelled.ok(), "cancellation produces a structured report");
  if (cancelled.ok()) {
    expect(!cancelled.value().succeeded && cancelled.value().cancelled &&
               cancelled.value().state == avant::ExecutionState::cancelled,
           "cancellation reaches the cancelled state");
  }

  runtime.value().shutdown();
  auto stopped = runtime.value().execute(request);
  expect(!stopped.ok(), "execution fails after shutdown");
  if (!stopped.ok()) {
    expect(stopped.status().code() == avant::StatusCode::unavailable,
           "shutdown reports unavailable");
  }
  const auto final = avant::ReservationBook::process_wide().snapshot();
  expect(final.reserved_cpu_cores == baseline.reserved_cpu_cores &&
             final.reserved_memory_bytes == baseline.reserved_memory_bytes,
         "success, timeout and cancellation release reservations");
}

void test_plan() {
  auto cpu = avant::discover_cpu();
  expect(cpu.ok(), "CPU discovery succeeds for planning");
  if (!cpu.ok()) {
    return;
  }
  expect(avant::find_workload("cpu-matmul") != nullptr,
         "workload registry contains cpu-matmul");
  expect(avant::find_framework_adapter("native-library") != nullptr,
         "framework registry contains native-library");
  expect(avant::workload_supports_framework("cpu-matmul", "native-library") &&
             !avant::workload_supports_framework("cpu-matmul", "pytorch"),
         "registry validates framework support");
  expect(avant::operation_is_executable("matmul") &&
             avant::operation_is_executable("attention") &&
             !avant::operation_is_executable("unknown-op"),
         "operation registry distinguishes implemented kernels from unknown "
         "operations");

  avant::ResourceRequest feasible;
  feasible.cpu_cores = 1;
  feasible.ram_bytes = 4096;
  auto decision = avant::plan(feasible, cpu.value());
  expect(decision.ok(), "small CPU plan is accepted");
  if (decision.ok()) {
    expect(decision.value().feasible &&
               decision.value().selected_device == "cpu:0" &&
               decision.value().selected_backend == "cpu-matmul",
           "small CPU plan selects cpu:0 and cpu-matmul");
    const std::string json = avant::to_json(feasible, decision.value());
    expect(json.find("\"avant.plan/v1\"") != std::string::npos,
           "plan JSON contains the schema");
    expect(json.find("\"capacity\"") != std::string::npos,
           "plan JSON reports effective capacity");
    expect(json.find("\"feasible\": true") != std::string::npos,
           "plan JSON reports feasibility");
  }

  auto unsupported_workload = feasible;
  unsupported_workload.workload = "pytorch-training";
  auto workload_decision = avant::plan(unsupported_workload, cpu.value());
  expect(workload_decision.ok(), "unsupported workload is a valid decision");
  if (workload_decision.ok()) {
    expect(!workload_decision.value().feasible &&
               workload_decision.value().reasons.front().find("not registered") !=
                   std::string::npos,
           "unsupported workload explains the missing registry entry");
  }

  auto unsupported_operation = feasible;
  unsupported_operation.operation = "unknown-op";
  auto operation_decision = avant::plan(unsupported_operation, cpu.value());
  expect(operation_decision.ok() && !operation_decision.value().feasible,
         "unknown operation is infeasible");
  if (operation_decision.ok()) {
    expect(operation_decision.value().reasons.front().find("not registered") !=
               std::string::npos,
           "operation rejection explains that the kernel is not registered");
  }

  auto unsupported_framework = feasible;
  unsupported_framework.framework = "pytorch";
  auto framework_decision = avant::plan(unsupported_framework, cpu.value());
  expect(framework_decision.ok(), "unsupported framework is a valid decision");
  if (framework_decision.ok()) {
    expect(!framework_decision.value().feasible &&
               framework_decision.value().reasons.front().find("proposed") !=
                   std::string::npos,
           "unsupported framework explains the missing adapter");
  }

  avant::CpuInfo fractional = cpu.value();
  fractional.affinity_cores = 1;
  fractional.effective_cores = 0.5;
  fractional.host_memory.available_known = true;
  fractional.host_memory.effective_available_bytes = 1024 * 1024;
  auto fractional_decision = avant::plan(feasible, fractional);
  expect(fractional_decision.ok(), "fractional capacity plan is a decision");
  if (fractional_decision.ok()) {
    expect(!fractional_decision.value().feasible &&
               fractional_decision.value().reasons.front().find("0.500000") !=
                   std::string::npos,
           "one core is infeasible under a 500 millicore quota");
  }

  avant::CpuInfo zero_quota = cpu.value();
  zero_quota.cpu_quota_limited = true;
  zero_quota.effective_cores = 0.0;
  auto zero_quota_decision = avant::plan(feasible, zero_quota);
  expect(zero_quota_decision.ok(), "zero CPU quota plan is a decision");
  if (zero_quota_decision.ok()) {
    expect(!zero_quota_decision.value().feasible &&
               zero_quota_decision.value().reasons.front().find(
                   "unknown or zero") != std::string::npos,
           "zero CPU quota is infeasible");
  }

  auto oversized = feasible;
  oversized.ram_bytes = UINT64_MAX / 2;
  auto rejected = avant::plan(oversized, cpu.value());
  expect(rejected.ok() && !rejected.value().feasible,
         "oversized RAM is infeasible");

  auto gpu = feasible;
  gpu.gpu_count = 1;
  gpu.vram_bytes = 1024;
  auto gpu_decision = avant::plan(gpu, cpu.value());
  expect(gpu_decision.ok() && !gpu_decision.value().feasible,
         "GPU request is infeasible in this build");
  if (gpu_decision.ok()) {
    expect(gpu_decision.value().reasons.front().find("GPU") !=
               std::string::npos,
           "GPU rejection explains the missing backend");
  }

  auto invalid = feasible;
  invalid.cpu_cores = 0;
  auto invalid_decision = avant::plan(invalid, cpu.value());
  expect(!invalid_decision.ok(), "zero CPU cores is invalid");
  if (!invalid_decision.ok()) {
    expect(invalid_decision.status().code() ==
               avant::StatusCode::invalid_argument,
           "zero CPU cores reports invalid_argument");
  }
}

void test_artificial_devices() {
  auto report = avant::discover_devices();
  expect(report.ok(), "artificial device discovery succeeds");
  if (!report.ok()) {
    return;
  }
  const auto& value = report.value();
  expect(value.schema == avant::kDeviceSchema,
         "device report uses avant.device/v1");
  const std::string device_json = avant::to_json(value);
  expect(avant::json::parse(device_json).ok(),
         "device report JSON parses");
  expect(device_json.find("\"gpus\"") != std::string::npos &&
             device_json.find("avant.hardware-gpu/v1") != std::string::npos,
         "device report includes physical GPU discovery");
  const avant::ArtificialDevice* cpu = nullptr;
  const avant::ArtificialDevice* gpu = nullptr;
  for (const auto& device : value.devices) {
    if (device.id == "cpu:0") {
      cpu = &device;
    }
    if (device.id == "gpu:0") {
      gpu = &device;
    }
  }
  expect(cpu != nullptr && cpu->type == "cpu" && cpu->executable &&
             cpu->state == avant::DeviceState::available,
         "cpu:0 is an executable available artificial CPU");
  if (cpu != nullptr) {
    expect(cpu->backend == "cpu-matmul",
           "cpu:0 uses the implemented cpu-matmul backend");
    expect(cpu->provenance == "physical",
           "cpu:0 preserves physical provenance");
    expect(!cpu->operations.empty() && cpu->operations.front().id == "matmul",
           "cpu:0 advertises only the implemented matmul operation");
    expect(cpu->logical_units > 0.0 && cpu->effective_units > 0.0,
           "cpu:0 reports logical and effective units separately");
  }
  expect(gpu != nullptr && gpu->type == "gpu" && !gpu->executable &&
             gpu->state == avant::DeviceState::unavailable,
         "gpu:0 is present and explicitly unavailable");
  if (gpu != nullptr) {
    expect(gpu->backend.empty() && gpu->declared_units == 0,
           "gpu:0 advertises no backend and no fabricated capacity");
  }
  bool host_memory = false;
  bool device_memory = false;
  bool remote_memory = false;
  for (const auto& memory : value.memory_domains) {
    if (memory.domain == "host_ram") {
      host_memory = memory.available;
    }
    if (memory.domain == "device_memory") {
      device_memory = memory.available;
    }
    if (memory.domain == "remote_memory") {
      remote_memory = !memory.available && !memory.local;
    }
  }
  expect(host_memory, "host RAM domain is available");
  expect(!device_memory, "device-memory domain is unavailable");
  expect(remote_memory, "remote memory is a non-local unavailable boundary");
  const std::string json = avant::to_json(value);
  expect(json.find("\"avant.device/v1\"") != std::string::npos,
         "device JSON contains its schema");
  expect(json.find("\"gpu:0\"") != std::string::npos,
         "device JSON includes the unavailable GPU");
  expect(avant::json::parse(json).ok(), "device JSON parses as valid JSON");

  const std::string definition_text = R"({
    "schema": "avant.hardware/v1",
    "pools": [
      {"id": "cpu-slice-test", "kind": "cpu", "parent": "cpu-ai", "units": 1},
      {"id": "sim-accelerator-test", "kind": "accelerator", "source": "simulated", "units": 2}
    ]
  })";
  auto definition = avant::parse_hardware_definition(definition_text);
  expect(definition.ok(), "test hardware definition parses");
  if (definition.ok()) {
    auto fabric = avant::create_fabric(definition.value());
    expect(fabric.ok(), "test hardware definition creates a fabric");
    if (fabric.ok()) {
      auto logical = avant::discover_devices(fabric.value());
      expect(logical.ok(), "created fabric produces a device view");
      if (logical.ok()) {
        const avant::ArtificialDevice* slice = nullptr;
        const avant::ArtificialDevice* simulated = nullptr;
        for (const auto& device : logical.value().devices) {
          if (device.id == "cpu-slice-test") {
            slice = &device;
          }
          if (device.id == "sim-accelerator-test") {
            simulated = &device;
          }
        }
        expect(slice != nullptr && slice->provenance == "logical" &&
                   slice->executable && slice->total_memory_bytes == 0,
               "logical CPU slice is executable without attached host memory");
        expect(simulated != nullptr && simulated->provenance == "simulated" &&
                   !simulated->executable,
               "simulated accelerator stays unavailable");
      }
    }
  }
}

void test_compute_engine() {
  expect(avant::compute::find_operation_info("attention") != nullptr,
         "attention is registered in the operation catalog");
  expect(avant::compute::operation_supports_dtype("matmul", "float32") &&
             avant::compute::operation_supports_dtype("matmul", "f64"),
         "matmul advertises short and descriptive floating-point dtypes");
  expect(avant::compute::unit_kind_supports_operation("vector", "relu") &&
             avant::compute::unit_kind_supports_operation("reduction",
                                                           "reduce_sum") &&
             avant::compute::unit_kind_supports_operation("transform",
                                                           "transpose") &&
             avant::compute::unit_kind_supports_operation("specialized",
                                                           "attention") &&
             avant::compute::unit_kind_supports_operation("specialized",
                                                           "softmax") &&
             avant::compute::unit_kind_supports_operation("general",
                                                           "matmul"),
         "processing-unit kinds map to their operation groups");

  auto memory = avant::HostMemoryEngine::create(4ULL * 1024ULL * 1024ULL);
  expect(memory.ok(), "compute test memory engine is created");
  if (!memory.ok()) {
    return;
  }
  const avant::compute::BufferAllocator allocator =
      [&memory](std::uint64_t bytes) {
        return memory.value().allocate(bytes, 64);
      };

  auto a = avant::compute::Tensor::from_values(
      {2, 2}, avant::compute::DType::f64, {1, 2, 3, 4}, allocator);
  auto bad_values = avant::compute::Tensor::from_values(
      {2, 2}, avant::compute::DType::f64, {1.0}, allocator);
  expect(!bad_values.ok() &&
             bad_values.status().code() == avant::StatusCode::invalid_argument,
         "tensor value count mismatch is rejected before allocation");
  auto b = avant::compute::Tensor::from_values(
      {2, 2}, avant::compute::DType::f64, {5, 6, 7, 8}, allocator);
  expect(a.ok() && b.ok(), "f64 tensors are created from values");
  if (!a.ok() || !b.ok()) {
    return;
  }
  expect(std::string(avant::compute::dtype_name(a.value().dtype())) == "f64" &&
             a.value().element_count() == 4 && a.value().bytes() == 32,
         "tensor reports dtype, element count and byte size");
  expect(a.value().get(0) == 1.0 && a.value().get(3) == 4.0,
         "tensor values are readable");

  auto matmul = avant::compute::execute_operation(
      "matmul", {a.value(), b.value()}, {}, 2, avant::StopToken{}, allocator);
  expect(matmul.ok(), "f64 matmul executes");
  if (matmul.ok()) {
    const auto values = matmul.value().output.values();
    expect(values.size() == 4 && values[0] == 19.0 && values[1] == 22.0 &&
               values[2] == 43.0 && values[3] == 50.0,
           "f64 matmul produces the expected result");
  }

  auto added = avant::compute::execute_operation(
      "add", {a.value(), b.value()}, {}, 2, avant::StopToken{}, allocator);
  expect(added.ok() && added.value().output.values()[0] == 6.0,
         "element-wise add executes");

  auto relu = avant::compute::execute_operation(
      "relu", {a.value()}, {}, 2, avant::StopToken{}, allocator);
  expect(relu.ok() && relu.value().output.values()[0] == 1.0,
         "relu activation executes");

  avant::compute::OperationParams scale_params;
  scale_params.scale = 2.0;
  auto scaled = avant::compute::execute_operation(
      "scale", {a.value()}, scale_params, 2, avant::StopToken{}, allocator);
  expect(scaled.ok() && scaled.value().output.values()[3] == 8.0,
         "scale operation executes");

  auto reduced = avant::compute::execute_operation(
      "reduce_sum", {a.value()}, {}, 2, avant::StopToken{}, allocator);
  expect(reduced.ok() && reduced.value().output.shape() ==
                              std::vector<std::uint64_t>({2}) &&
             reduced.value().output.values()[0] == 3.0 &&
             reduced.value().output.values()[1] == 7.0,
         "reduce_sum reduces the last dimension");

  auto wide = avant::compute::Tensor::from_values(
      {2, 3}, avant::compute::DType::f64, {1, 2, 3, 4, 5, 6}, allocator);
  expect(wide.ok(), "rectangular tensor is created");
  if (wide.ok()) {
    auto transposed = avant::compute::execute_operation(
        "transpose", {wide.value()}, {}, 2, avant::StopToken{}, allocator);
    expect(transposed.ok() &&
               transposed.value().output.shape() ==
                   std::vector<std::uint64_t>({3, 2}) &&
               transposed.value().output.get(0) == 1.0 &&
               transposed.value().output.get(1) == 4.0,
           "transpose changes the tensor layout");
  }

  auto q = avant::compute::Tensor::from_values(
      {2, 2}, avant::compute::DType::f64, {0, 0, 0, 0}, allocator);
  auto v = avant::compute::Tensor::from_values(
      {2, 2}, avant::compute::DType::f64, {10, 20, 30, 40}, allocator);
  expect(q.ok() && v.ok(), "attention inputs are created");
  if (q.ok() && v.ok()) {
    auto attention = avant::compute::execute_operation(
        "attention", {q.value(), q.value(), v.value()}, {}, 2,
        avant::StopToken{}, allocator);
    expect(attention.ok() &&
               attention.value().output.values() ==
                   std::vector<double>({20, 30, 20, 30}),
           "uniform attention returns row means of the value tensor");
    avant::compute::OperationParams causal_params;
    causal_params.causal = true;
    auto causal_attention = avant::compute::execute_operation(
        "attention", {q.value(), q.value(), v.value()}, causal_params, 2,
        avant::StopToken{}, allocator);
    expect(causal_attention.ok() &&
               causal_attention.value().output.values() ==
                   std::vector<double>({10, 20, 20, 30}),
           "causal attention masks future key positions");
    auto batch_q = avant::compute::Tensor::from_values(
        {2, 2, 2}, avant::compute::DType::f64, {0, 0, 0, 0, 0, 0, 0, 0},
        allocator);
    auto batch_v = avant::compute::Tensor::from_values(
        {2, 2, 2}, avant::compute::DType::f64,
        {10, 20, 30, 40, 1, 2, 3, 4}, allocator);
    expect(batch_q.ok() && batch_v.ok(), "batched attention inputs are created");
    if (batch_q.ok() && batch_v.ok()) {
      auto batched_attention = avant::compute::execute_operation(
          "attention", {batch_q.value(), batch_q.value(), batch_v.value()}, {},
          2, avant::StopToken{}, allocator);
      expect(batched_attention.ok() &&
                 batched_attention.value().output.values() ==
                     std::vector<double>({20, 30, 20, 30, 2, 3, 2, 3}),
             "batched attention keeps each batch independent");
    }
    auto normalized = avant::compute::execute_operation(
        "layer_norm", {v.value()}, {}, 2, avant::StopToken{}, allocator);
    expect(normalized.ok() &&
               std::abs(normalized.value().output.values()[0] + 1.0) < 1e-6 &&
               std::abs(normalized.value().output.values()[1] - 1.0) < 1e-6,
           "layer_norm normalizes each row");
    auto softmax = avant::compute::execute_operation(
        "softmax", {v.value()}, {}, 2, avant::StopToken{}, allocator);
    expect(softmax.ok() &&
               std::abs(softmax.value().output.values()[0] +
                        softmax.value().output.values()[1] - 1.0) <
                   1e-9,
           "softmax produces a normalized row");
  }

  const std::string workload = R"({
    "schema": "avant.workload/v1",
    "id": "compute-smoke",
    "inputs": [
      {"id": "a", "shape": [2, 2], "dtype": "f64", "values": [1, 2, 3, 4]},
      {"id": "b", "shape": [2, 2], "dtype": "f64", "values": [5, 6, 7, 8]}
    ],
    "nodes": [
      {"id": "mm", "operation": "matmul", "inputs": ["a", "b"]},
      {"id": "act", "operation": "relu", "inputs": ["mm"]}
    ],
    "outputs": ["act"]
  })";
  auto graph = avant::compute::parse_compute_graph(workload);
  expect(graph.ok() && graph.value().nodes.size() == 2,
         "avant.workload/v1 parses into a graph");
  if (graph.ok()) {
    auto serialized = avant::compute::to_json(graph.value());
    auto reparsed = avant::compute::parse_compute_graph(serialized);
    expect(reparsed.ok(), "serialized compute graph parses again");
  }
  auto placed_graph = avant::compute::parse_compute_graph(R"({
    "schema": "avant.workload/v1",
    "id": "placed-graph",
    "inputs": [
      {"id": "a", "shape": [2, 2], "dtype": "f64", "values": [1, 2, 3, 4]}
    ],
    "nodes": [
      {"id": "act", "operation": "relu", "inputs": ["a"],
       "unit": "vpu:0", "memory_space": "tensor:0"}
    ],
    "outputs": ["act"]
  })");
  expect(placed_graph.ok() && placed_graph.value().nodes.front().unit ==
                                  "vpu:0" &&
             placed_graph.value().nodes.front().memory_space == "tensor:0",
         "workload nodes accept unit and memory-space affinity");
  if (placed_graph.ok()) {
    const std::string placed_json =
        avant::compute::to_json(placed_graph.value());
    expect(placed_json.find("\"unit\":\"vpu:0\"") != std::string::npos &&
               placed_json.find("\"memory_space\":\"tensor:0\"") !=
                   std::string::npos,
           "serialized workload preserves node placement");
  }
  expect(!avant::compute::parse_compute_graph(
              R"({"schema":"avant.workload/v2","inputs":[],"nodes":[],"outputs":[]})")
              .ok(),
         "unknown workload schema is rejected");
  expect(!avant::compute::parse_compute_graph(R"({
    "schema": "avant.workload/v1",
    "inputs": [{"id": "a", "shape": [1], "dtype": "f64", "values": [1]}],
    "nodes": [{"id": "n", "operation": "relu", "inputs": ["a"]}],
    "outputs": ["missing"]
  })").ok(),
         "unknown workload outputs are rejected during parsing");
  expect(!avant::compute::parse_compute_graph(R"({
    "schema": "avant.workload/v1",
    "inputs": [{"id": "a", "shape": [2], "dtype": "f64", "values": [1, 2]}],
    "nodes": [{"id": "n", "operation": "layer_norm", "inputs": ["a"],
               "params": {"epsilon": -1}}],
    "outputs": ["n"]
  })").ok(),
         "negative layer-normalization epsilon is rejected");
  auto benchmark = avant::compute::make_benchmark_graph("attention", "f64", 8);
  expect(benchmark.ok() && benchmark.value().nodes.size() == 1,
         "benchmark graph is generated for attention");
  expect(!avant::compute::make_benchmark_graph(
              "matmul", "f64",
              avant::compute::kMaxBenchmarkMatrixSize + 1)
              .ok(),
         "benchmark generation rejects oversized matrices");

  auto graph_memory =
      avant::HostMemoryEngine::create(64ULL * 1024ULL * 1024ULL);
  expect(graph_memory.ok(), "operation matrix test memory is created");
  if (graph_memory.ok()) {
    const avant::compute::BufferAllocator graph_allocator =
        [&graph_memory](std::uint64_t bytes) {
          return graph_memory.value().allocate(bytes, 64);
        };
    avant::compute::GraphExecutionContext matrix_context;
    matrix_context.threads = 1;
    matrix_context.allocate = graph_allocator;
    matrix_context.select_unit = [](std::string_view,
                                    avant::compute::DType) {
      return avant::Result<avant::compute::UnitRoute>(
          avant::compute::UnitRoute{"test:0", "cpu-kernel"});
    };
    for (const auto& operation : avant::compute::operation_catalog()) {
      for (const auto& dtype : operation.dtypes) {
        auto generated = avant::compute::make_benchmark_graph(
            operation.id, dtype, 4);
        expect(generated.ok(), "benchmark graph is generated for " +
                                   operation.id + "/" + dtype);
        if (!generated.ok()) {
          continue;
        }
        auto executed = avant::compute::execute_graph(
            generated.value(), matrix_context);
        expect(executed.ok() && executed.value().succeeded,
               "advertised operation executes: " + operation.id + "/" +
                   dtype);
        if (executed.ok()) {
          expect(executed.value().node_count == 1 &&
                     executed.value().nodes.size() == 1,
                 "operation report carries one executed node: " +
                     operation.id + "/" + dtype);
        }
      }
    }
  }

  avant::compute::OperationParams negative_scale;
  negative_scale.scale = -1.0;
  auto invalid_attention = avant::compute::execute_operation(
      "attention", {a.value(), b.value(), b.value()}, negative_scale, 1,
      avant::StopToken{}, allocator);
  expect(!invalid_attention.ok(),
         "attention rejects a negative explicit scale");
  avant::StopSource cancelled_operation;
  cancelled_operation.request_stop();
  auto cancelled_result = avant::compute::execute_operation(
      "relu", {a.value()}, {}, 1, cancelled_operation.get_token(), allocator);
  expect(!cancelled_result.ok() &&
             cancelled_result.status().code() ==
                 avant::StatusCode::unavailable,
         "operation honors a pre-cancelled stop token");

  auto zero_graph = avant::compute::parse_compute_graph(R"({
    "schema": "avant.workload/v1",
    "id": "zero-inputs",
    "inputs": [
      {"id": "a", "shape": [2, 2], "dtype": "f64"},
      {"id": "b", "shape": [2, 2], "dtype": "f64"}
    ],
    "nodes": [{"id": "sum", "operation": "add", "inputs": ["a", "b"]}],
    "outputs": ["sum"]
  })");
  expect(zero_graph.ok(), "workload inputs may omit explicit values");
  if (zero_graph.ok()) {
    avant::compute::GraphExecutionContext context;
    context.threads = 1;
    context.allocate = allocator;
    context.select_unit = [](std::string_view, avant::compute::DType) {
      return avant::Result<avant::compute::UnitRoute>(
          avant::compute::UnitRoute{"test:0", "cpu-kernel"});
    };
    auto report = avant::compute::execute_graph(zero_graph.value(), context);
    expect(report.ok() && report.value().succeeded &&
               report.value().outputs.size() == 1 &&
               report.value().outputs[0].values ==
                   std::vector<double>({0, 0, 0, 0}),
           "omitted workload values initialize tensors to zero");
  }

  auto parallel_graph = avant::compute::parse_compute_graph(R"({
    "schema": "avant.workload/v1",
    "id": "parallel-workload",
    "inputs": [
      {"id": "a", "shape": [2, 2], "dtype": "f64", "values": [1, 2, 3, 4]},
      {"id": "b", "shape": [2, 2], "dtype": "f64", "values": [5, 6, 7, 8]},
      {"id": "c", "shape": [2, 2], "dtype": "f64", "values": [2, 4, 6, 8]},
      {"id": "d", "shape": [2, 2], "dtype": "f64", "values": [1, 3, 5, 7]}
    ],
    "nodes": [
      {"id": "left", "operation": "add", "inputs": ["a", "b"]},
      {"id": "right", "operation": "add", "inputs": ["c", "d"]},
      {"id": "total", "operation": "add", "inputs": ["left", "right"]}
    ],
    "outputs": ["total"]
  })");
  expect(parallel_graph.ok(), "parallel workload graph parses");
  if (parallel_graph.ok()) {
    avant::compute::GraphExecutionContext context;
    context.threads = 2;
    context.allocate = allocator;
    std::atomic<int> selection_arrivals{0};
    context.select_unit = [&selection_arrivals](std::string_view,
                                                avant::compute::DType) {
      selection_arrivals.fetch_add(1, std::memory_order_acq_rel);
      const auto deadline =
          std::chrono::steady_clock::now() + std::chrono::seconds(2);
      while (selection_arrivals.load(std::memory_order_acquire) < 2 &&
             std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
      }
      return avant::Result<avant::compute::UnitRoute>(
          avant::compute::UnitRoute{"test:0", "cpu-kernel"});
    };
    auto report =
        avant::compute::execute_graph(parallel_graph.value(), context);
    expect(report.ok() && report.value().succeeded,
           "independent workload nodes execute");
    if (report.ok()) {
      expect(report.value().scheduler == "dependency-ready" &&
                 report.value().max_active_nodes == 2,
             "independent nodes run with a bounded parallel schedule");
      expect(report.value().nodes.size() == 3 &&
                 report.value().nodes[0].id == "left" &&
                 report.value().nodes[1].id == "right" &&
                 report.value().nodes[2].id == "total",
             "node reports remain deterministic in topological order");
      expect(report.value().nodes[0].worker_threads >= 1 &&
                 report.value().nodes[2].worker_threads >= 1,
             "each node records its allocated worker budget");
      expect(report.value().outputs.size() == 1 &&
                 report.value().outputs.front().values ==
                     std::vector<double>({9, 15, 21, 27}),
             "parallel workload preserves deterministic output values");
      const std::string parallel_json =
          avant::compute::to_json(report.value());
      expect(parallel_json.find("\"scheduler\": \"dependency-ready\"") !=
                     std::string::npos &&
                 parallel_json.find("\"max_active_nodes\": 2") !=
                     std::string::npos &&
                 parallel_json.find("\"worker_threads\"") !=
                     std::string::npos,
             "parallel workload report serializes scheduler evidence");
    }

    avant::compute::GraphExecutionContext sequential_context = context;
    sequential_context.threads = 1;
    auto sequential = avant::compute::execute_graph(
        parallel_graph.value(), sequential_context);
    expect(sequential.ok() && sequential.value().succeeded &&
               sequential.value().scheduler == "sequential" &&
               sequential.value().max_active_nodes == 1,
           "one worker keeps workload execution sequential");

    avant::StopSource cancelled_graph;
    cancelled_graph.request_stop();
    auto cancelled = avant::compute::execute_graph(
        parallel_graph.value(), context, cancelled_graph.get_token());
    expect(cancelled.ok() && !cancelled.value().succeeded &&
               cancelled.value().state == avant::ExecutionState::cancelled,
           "parallel workload honors a pre-cancelled stop token");

    auto concurrent_first = std::async(std::launch::async, [&] {
      return avant::compute::execute_graph(parallel_graph.value(), context);
    });
    auto concurrent_second = std::async(std::launch::async, [&] {
      return avant::compute::execute_graph(parallel_graph.value(), context);
    });
    auto first_result = concurrent_first.get();
    auto second_result = concurrent_second.get();
    expect(first_result.ok() && second_result.ok() &&
               first_result.value().succeeded &&
               second_result.value().succeeded &&
               first_result.value().outputs.front().checksum ==
                   second_result.value().outputs.front().checksum,
           "independent graph executions run concurrently and deterministically");
  }

  if (placed_graph.ok()) {
    avant::compute::GraphExecutionContext context;
    context.threads = 1;
    context.allocate = allocator;
    context.select_unit = [](std::string_view, avant::compute::DType) {
      return avant::Result<avant::compute::UnitRoute>(
          avant::compute::UnitRoute{"vpu:0", "cpu-kernel"});
    };
    auto report =
        avant::compute::execute_graph(placed_graph.value(), context);
    expect(report.ok() && !report.value().succeeded &&
               !report.value().reasons.empty() &&
               report.value().reasons.front().find("placement") !=
                   std::string::npos,
           "explicit node placement is never silently ignored");
  }

  const std::string architecture = R"({
    "schema": "avant.architecture/v1",
    "id": "heterogeneous-compute-test",
    "kind": "heterogeneous",
    "workload": "attention",
    "backend": "cpu-kernel",
    "processing_units": [
      {"id": "vpu:0", "kind": "vector", "count": 1, "threads": 1,
       "operations": ["relu"], "dtypes": ["float64"]},
      {"id": "tpu:0", "kind": "tensor", "count": 1, "threads": 2,
       "operations": ["matmul", "attention", "layer_norm"], "dtypes": ["float64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 4194304, "alignment": 64},
      {"id": "tensor:0", "domain": "tensor_memory", "bytes": 2097152, "alignment": 64}
    ],
    "interconnects": [
      {"id": "link:0", "from": "vpu:0", "to": "host:0", "mechanism": "host_memcpy", "local": true},
      {"id": "link:1", "from": "tpu:0", "to": "tensor:0", "mechanism": "host_memcpy", "local": true},
      {"id": "link:2", "from": "vpu:0", "to": "tensor:0", "mechanism": "host_memcpy", "local": true}
    ],
    "queues": [{"id": "queue:0", "depth": 4, "policy": "fifo"}],
    "scheduling": {"policy": "fifo", "isolation": "process-local"}
  })";
  auto parsed = avant::parse_architecture(architecture);
  expect(parsed.ok(), "heterogeneous architecture parses");
  if (!parsed.ok()) {
    return;
  }
  const std::string serialized = avant::to_json(parsed.value());
  auto round_trip = avant::parse_architecture(serialized);
  expect(round_trip.ok() && round_trip.value().id == parsed.value().id &&
             round_trip.value().processing_units.size() ==
                 parsed.value().processing_units.size() &&
             round_trip.value().memory_spaces.size() ==
                 parsed.value().memory_spaces.size(),
         "architecture serialization round-trips through the parser");
  if (round_trip.ok()) {
    expect(avant::to_json(round_trip.value()) == serialized,
           "architecture serialization is stable after a round trip");
  }
  auto compiled = avant::compile_architecture(parsed.value());
  expect(compiled.ok() && compiled.value().executable,
         "heterogeneous architecture compiles as executable");
  std::string artificial_text = architecture;
  const auto heterogeneous_kind = artificial_text.find("\"heterogeneous\"");
  if (heterogeneous_kind != std::string::npos) {
    artificial_text.replace(heterogeneous_kind, std::strlen("\"heterogeneous\""),
                            "\"artificial\"");
  }
  auto artificial = avant::parse_architecture(artificial_text);
  expect(artificial.ok(), "artificial architecture parses");
  if (artificial.ok()) {
    auto artificial_compiled =
        avant::compile_architecture(artificial.value());
    expect(artificial_compiled.ok() &&
               artificial_compiled.value().executable &&
               artificial_compiled.value().kind == "artificial",
           "artificial architecture compiles as executable");
  }
  if (!compiled.ok()) {
    return;
  }
  bool tensor_memory = false;
  for (const auto& space : compiled.value().memory_spaces) {
    if (space.id == "tensor:0") {
      tensor_memory = space.host_backed && space.available;
    }
  }
  expect(tensor_memory, "tensor memory is host-backed and available");

  avant::DeviceRegistry registry;
  expect(registry.register_device(std::move(compiled.value())).ok(),
         "heterogeneous device registers");
  auto snapshot = registry.snapshot("heterogeneous-compute-test");
  expect(snapshot.ok() && snapshot.value().id == "heterogeneous-compute-test",
         "registry snapshot returns an owned device copy");
  expect(!registry.snapshot("missing-device").ok(),
         "registry snapshot reports an unknown device");
  avant::DeviceWorkloadRequest auto_request;
  auto_request.document = workload;
  auto_request.threads = 1;
  auto auto_report = avant::execute_workload(
      registry, "heterogeneous-compute-test", auto_request);
  expect(auto_report.ok() && auto_report.value().succeeded &&
             auto_report.value().memory_space == "tensor:0",
         "workload auto-selects a memory space that supports every node");

  avant::DeviceWorkloadRequest request;
  request.document = workload;
  request.memory_space = "tensor:0";
  request.threads = 1;
  auto report = avant::execute_workload(registry, "heterogeneous-compute-test",
                                        request);
  expect(report.ok() && report.value().succeeded,
         "heterogeneous workload executes");
  if (report.ok()) {
    expect(report.value().memory_space == "tensor:0",
           "workload executes in the requested memory space");
    expect(report.value().nodes.size() == 2 &&
               report.value().nodes[0].unit == "tpu:0" &&
               report.value().nodes[1].unit == "vpu:0",
           "workload nodes select tensor and vector units");
    expect(report.value().outputs.size() == 1 &&
               report.value().outputs.front().values ==
                   std::vector<double>({19, 22, 43, 50}),
           "workload output preserves deterministic values");
    const std::string json = avant::compute::to_json(report.value());
    expect(avant::json::parse(json).ok(),
           "workload execution report is valid JSON");
  }
  auto kernel_backend = avant::create_backend("cpu-kernel");
  expect(kernel_backend.ok(), "cpu-kernel backend is available");
  if (kernel_backend.ok()) {
    avant::BackendExecutionRequest backend_request;
    backend_request.operation = "attention";
    backend_request.dtype = "f64";
    backend_request.matrix_size = 4;
    backend_request.threads = 1;
    auto execution = kernel_backend.value()->execute(backend_request);
    expect(execution.ok() && execution.value().succeeded &&
               execution.value().backend == "cpu-kernel" &&
               execution.value().node_count == 1,
           "cpu-kernel backend executes a tensor benchmark graph");
    avant::BackendExecutionRequest too_many_threads = backend_request;
    too_many_threads.threads = std::numeric_limits<unsigned>::max();
    auto rejected_threads =
        kernel_backend.value()->execute(too_many_threads);
    expect(!rejected_threads.ok() &&
               rejected_threads.status().code() ==
                   avant::StatusCode::resource_exhausted,
           "cpu-kernel backend rejects threads beyond measured capacity");
    avant::BackendExecutionRequest too_much_memory = backend_request;
    too_much_memory.ram_bytes = std::numeric_limits<std::uint64_t>::max();
    auto rejected_memory =
        kernel_backend.value()->execute(too_much_memory);
    expect(!rejected_memory.ok() &&
               rejected_memory.status().code() ==
                   avant::StatusCode::resource_exhausted,
           "cpu-kernel backend rejects memory beyond measured availability");
  }
}

void test_construction_engine() {
  const std::string cpu_spec = R"({
    "schema": "avant.architecture/v1",
    "id": "cpu-matrix-test",
    "kind": "cpu",
    "workload": "inference",
    "backend": "cpu-matmul",
    "processing_units": [
      {"id": "mpu:0", "kind": "matrix", "count": 1, "threads": 1,
       "operations": ["matmul"], "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 8388608,
       "alignment": 64, "local": true}
    ],
    "interconnects": [
      {"id": "link:host", "from": "mpu:0", "to": "host:0",
       "mechanism": "host_memcpy", "local": true}
    ],
    "queues": [{"id": "queue:0", "depth": 2, "policy": "fifo"}],
    "scheduling": {"policy": "fifo", "isolation": "process-local"}
  })";
  auto parsed = avant::parse_architecture(cpu_spec);
  expect(parsed.ok(), "valid architecture document parses");
  if (parsed.ok()) {
    auto compiled = avant::compile_architecture(parsed.value());
    expect(compiled.ok(), "valid architecture compiles");
    if (compiled.ok()) {
      const auto& device = compiled.value();
      expect(device.executable && device.state == avant::DeviceState::configured,
             "valid CPU architecture is configured, not operational");
      expect(device.worker_threads == 1, "compiled CPU device reports workers");
      expect(device.workload == "inference",
             "compiled device preserves its workload intent");
      expect(device.processing_units.size() == 1 &&
                 device.processing_units.front().executable,
             "matrix processing unit is executable");
      expect(device.memory_spaces.size() == 1 &&
                 device.memory_spaces.front().available,
             "host memory space is available");
      expect(device.interconnects.size() == 1 &&
                 device.interconnects.front().supported,
             "host interconnect is supported");
      expect(device.queues.size() == 1 && device.queues.front().available,
             "FIFO execution queue is available");
      const std::string json = avant::to_json(device);
      expect(json.find("\"avant.compiled/v1\"") != std::string::npos,
             "compiled JSON contains its schema");
      expect(avant::json::parse(json).ok(),
             "compiled JSON parses as valid JSON");

      avant::DeviceRegistry registry;
      expect(registry.register_device(device).ok(),
             "compiled device registers");
      expect(registry.size() == 1, "registry contains one device");
      expect(!registry.register_device(device).ok(),
             "duplicate device registration is rejected");
      expect(registry.find("cpu-matrix-test") != nullptr,
             "registered device can be found");

      avant::DeviceExecutionRequest request;
      request.matrix_size = 32;
      auto report = avant::execute_device(registry, "cpu-matrix-test", request);
      expect(report.ok() && report.value().succeeded,
             "compiled CPU device executes a real workload");
      if (report.ok()) {
        expect(report.value().device_kind == "cpu" &&
                   report.value().processing_unit == "mpu:0" &&
                   report.value().queue_id == "queue:0" &&
                   report.value().memory_space == "host:0" &&
                   !report.value().software_emulation,
               "execution report identifies unit, queue and memory");
        expect(report.value().checksum != 0,
               "execution produces a deterministic checksum");
      }
      const avant::CompiledDevice* registered =
          registry.find("cpu-matrix-test");
      expect(registered != nullptr &&
                 registered->state == avant::DeviceState::available,
             "successful execution moves the device to available");

      avant::DeviceExecutionRequest bad_size;
      bad_size.matrix_size = 1;
      auto bad = avant::execute_device(registry, "cpu-matrix-test", bad_size);
      expect(!bad.ok() &&
                 bad.status().code() == avant::StatusCode::invalid_argument,
             "invalid execution is rejected");
      avant::DeviceExecutionRequest bad_operation;
      bad_operation.matrix_size = 32;
      bad_operation.operation = "attention";
      auto unsupported =
          avant::execute_device(registry, "cpu-matrix-test", bad_operation);
      expect(!unsupported.ok() &&
                 unsupported.status().code() == avant::StatusCode::unsupported,
             "unsupported operation cannot execute on the composed device");

      avant::DeviceExecutionRequest timed;
      timed.matrix_size = 512;
      timed.timeout_ms = 1;
      auto timed_report =
          avant::execute_device(registry, "cpu-matrix-test", timed);
      expect(timed_report.ok() && !timed_report.value().succeeded &&
                 timed_report.value().timed_out,
             "execution timeout returns a terminated report");
      auto recovered =
          avant::execute_device(registry, "cpu-matrix-test", request);
      expect(recovered.ok() && recovered.value().succeeded,
             "device executes again after a timed-out allocation path");

      auto memory = avant::ConstructedMemory::create(device);
      expect(memory.ok(), "compiled memory spaces construct");
      if (memory.ok()) {
        auto first = memory.value().allocate("host:0", 1024);
        expect(first.ok(), "constructed memory allocates within its limit");
        expect(memory.value().stats("host:0").current_bytes == 1024,
               "constructed memory accounts allocation");
        auto over = memory.value().allocate("host:0", 8388608);
        expect(!over.ok() &&
                   over.status().code() ==
                       avant::StatusCode::resource_exhausted,
               "constructed memory enforces its allocation limit");
        if (first.ok()) {
          auto second = memory.value().allocate("host:0", 1024);
          expect(second.ok(), "second allocation fits");
          if (second.ok()) {
            auto* source = first.value().as<std::uint64_t>();
            auto* destination = second.value().as<std::uint64_t>();
            source[0] = 123456789;
            auto transfer = memory.value().transfer(
                "host:0", "host:0", source, destination, sizeof(std::uint64_t));
            expect(transfer.ok() && transfer.value().bytes == sizeof(std::uint64_t) &&
                       transfer.value().mechanism == "host_memcpy" &&
                       transfer.value().measured &&
                       destination[0] == source[0],
                   "host memory transfer is real and measured");
          }
        }
        if (first.ok()) {
          first.value().reset();
        }
        expect(memory.value().stats("host:0").current_bytes == 0,
               "allocation release returns all accounted bytes");
      }
    }
  }

  const std::string split_spec = R"({
    "schema": "avant.architecture/v1",
    "id": "split-memory-test",
    "kind": "cpu",
    "backend": "cpu-kernel",
    "processing_units": [
      {"id": "mpu:matrix", "kind": "matrix", "count": 1, "threads": 1,
       "operations": ["matmul"], "dtypes": ["f64"]},
      {"id": "vpu:vector", "kind": "vector", "count": 1, "threads": 1,
       "operations": ["add", "relu"], "dtypes": ["f64"]}
    ],
    "memory_spaces": [
      {"id": "host:matrix", "domain": "host_ram", "bytes": 8388608},
      {"id": "host:vector", "domain": "host_ram", "bytes": 8388608}
    ],
    "interconnects": [
      {"id": "link:matrix", "from": "mpu:matrix", "to": "host:matrix"},
      {"id": "link:vector", "from": "vpu:vector", "to": "host:vector"},
      {"id": "link:memory", "from": "host:matrix", "to": "host:vector",
       "mechanism": "host_memcpy", "synchronization": "synchronous",
       "bandwidth_bytes_per_second": 1000000000, "latency_ns": 100,
       "measured": true}
    ],
    "queues": [{"id": "queue:0", "depth": 2, "policy": "fifo"}]
  })";
  auto split_parsed = avant::parse_architecture(split_spec);
  expect(split_parsed.ok(), "split-memory architecture parses");
  if (split_parsed.ok()) {
    auto split = avant::compile_architecture(split_parsed.value());
    expect(split.ok() && split.value().executable,
           "split-memory architecture compiles");
    if (split.ok()) {
      auto memory = avant::ConstructedMemory::create(split.value());
      expect(memory.ok(), "split-memory spaces construct");
      if (memory.ok()) {
        auto left = memory.value().allocate("host:matrix", 4096);
        auto right = memory.value().allocate("host:vector", 4096);
        expect(left.ok() && right.ok(), "split-memory allocations succeed");
        if (left.ok() && right.ok()) {
          auto* source = left.value().as<unsigned char>();
          auto* destination = right.value().as<unsigned char>();
          for (std::size_t index = 0; index < 4096; ++index) {
            source[index] = static_cast<unsigned char>(index % 251);
          }
          auto transfer = memory.value().transfer(
              "host:matrix", "host:vector", source, destination, 4096);
          expect(transfer.ok() && transfer.value().link_id == "link:memory" &&
                     transfer.value().measured && transfer.value().verified &&
                     transfer.value().duration_ns >=
                         transfer.value().duration_us * 1000ULL &&
                     transfer.value().declared_bandwidth_bytes_per_second ==
                         1000000000 &&
                     transfer.value().declared_latency_ns == 100 &&
                     std::memcmp(source, destination, 4096) == 0,
                 "cross-space transfer uses the compiled interconnect");
          auto zero_transfer = memory.value().transfer(
              "host:matrix", "host:vector", source, destination, 0);
          expect(!zero_transfer.ok() &&
                     zero_transfer.status().code() ==
                         avant::StatusCode::invalid_argument,
                 "zero-byte transfer is rejected");
          auto overlapping = memory.value().transfer(
              "host:matrix", "host:matrix", source, source + 1, 8);
          expect(!overlapping.ok() &&
                     overlapping.status().code() ==
                         avant::StatusCode::invalid_argument,
                 "overlapping transfer is rejected");
        }
      }

      auto add_graph = avant::compute::make_benchmark_graph("add", "f64", 8);
      expect(add_graph.ok(), "add workload graph builds");
      if (add_graph.ok()) {
        avant::DeviceWorkloadRequest wrong_space;
        wrong_space.document = avant::compute::to_json(add_graph.value());
        wrong_space.memory_space = "host:matrix";
        auto rejected = avant::execute_workload(split.value(), wrong_space);
        expect(rejected.ok() && !rejected.value().succeeded,
               "workload rejects a memory space with no compatible unit");

        avant::DeviceWorkloadRequest right_space;
        right_space.document = avant::compute::to_json(add_graph.value());
        right_space.memory_space = "host:vector";
        auto accepted = avant::execute_workload(split.value(), right_space);
        expect(accepted.ok() && accepted.value().succeeded &&
                   accepted.value().memory_space == "host:vector",
               "workload executes through the connected memory space");
      }

      const std::string placed_workload = R"({
        "schema": "avant.workload/v1",
        "id": "placed-memory-workload",
        "inputs": [
          {"id": "a", "shape": [2, 2], "dtype": "f64", "values": [1, 2, 3, 4]},
          {"id": "b", "shape": [2, 2], "dtype": "f64", "values": [5, 6, 7, 8]}
        ],
        "nodes": [
          {"id": "mm", "operation": "matmul", "inputs": ["a", "b"],
           "unit": "mpu:matrix", "memory_space": "host:matrix"},
          {"id": "act", "operation": "relu", "inputs": ["mm"],
           "unit": "vpu:vector", "memory_space": "host:vector"}
        ],
        "outputs": ["act"]
      })";
      avant::DeviceWorkloadRequest placed_request;
      placed_request.document = placed_workload;
      placed_request.memory_space = "host:matrix";
      placed_request.threads = 1;
      auto placed = avant::execute_workload(split.value(), placed_request);
      expect(placed.ok() && placed.value().succeeded,
             "workload executes with explicit per-node placement");
      if (placed.ok()) {
        const auto& report = placed.value();
        expect(report.nodes.size() == 2 &&
                   report.nodes[0].memory_space == "host:matrix" &&
                   report.nodes[1].memory_space == "host:vector",
               "node reports preserve the selected memory spaces");
        expect(report.nodes.size() == 2 &&
                   report.nodes[0].unit == "mpu:matrix" &&
                   report.nodes[1].unit == "vpu:vector",
               "node reports preserve explicit unit affinity");
        expect(report.nodes.size() == 2 &&
                   report.nodes[1].input_transfer_bytes == 2 * 2 * 8,
               "cross-space inputs are copied and accounted");
        expect(report.transfers.size() == 1 &&
                   report.transfers.front().from == "host:matrix" &&
                   report.transfers.front().to == "host:vector" &&
                   report.transfers.front().link_id == "link:memory" &&
                   report.transfers.front().verified,
               "cross-space workload transfer uses the compiled interconnect");
        expect(report.outputs.size() == 1 &&
                   report.outputs.front().memory_space == "host:vector" &&
                   report.outputs.front().values ==
                       std::vector<double>({19, 22, 43, 50}),
               "placed workload produces the expected output in its target "
               "space");
        const std::string placed_json =
            avant::compute::to_json(report);
        expect(avant::json::parse(placed_json).ok() &&
                   placed_json.find("\"transfers\"") != std::string::npos &&
                   placed_json.find("\"input_transfer_bytes\"") !=
                       std::string::npos,
               "placed workload report serializes transfer evidence");
      }

      const std::string invalid_placement = R"({
        "schema": "avant.workload/v1",
        "inputs": [
          {"id": "a", "shape": [2, 2], "dtype": "f64", "values": [1, 2, 3, 4]},
          {"id": "b", "shape": [2, 2], "dtype": "f64", "values": [5, 6, 7, 8]}
        ],
        "nodes": [
          {"id": "mm", "operation": "matmul", "inputs": ["a", "b"],
           "unit": "mpu:matrix", "memory_space": "host:matrix"},
          {"id": "act", "operation": "relu", "inputs": ["mm"],
           "unit": "mpu:matrix", "memory_space": "host:vector"}
        ],
        "outputs": ["act"]
      })";
      avant::DeviceWorkloadRequest invalid_request;
      invalid_request.document = invalid_placement;
      invalid_request.memory_space = "host:matrix";
      invalid_request.threads = 1;
      auto invalid =
          avant::execute_workload(split.value(), invalid_request);
      expect(invalid.ok() && !invalid.value().succeeded &&
                 !invalid.value().reasons.empty(),
             "workload rejects a unit that is not connected to its requested "
             "memory space");

      avant::DeviceExecutionRequest matrix;
      matrix.operation = "matmul";
      matrix.dtype = "f64";
      matrix.matrix_size = 8;
      auto matrix_report = avant::execute_device(split.value(), matrix);
      expect(matrix_report.ok() && matrix_report.value().succeeded &&
                 matrix_report.value().memory_space == "host:matrix",
             "device execution selects memory connected to its unit");
    }
  }

  auto specialized = avant::parse_architecture(R"({
    "schema": "avant.architecture/v1",
    "id": "specialized-attention-test",
    "kind": "cpu",
    "backend": "cpu-kernel",
    "processing_units": [
      {"id": "spu:0", "kind": "specialized", "count": 1, "threads": 1,
       "operations": ["attention"], "dtypes": ["f64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 8388608}
    ],
    "interconnects": [
      {"id": "link:host", "from": "spu:0", "to": "host:0"}
    ],
    "queues": [{"id": "queue:0"}]
  })");
  expect(specialized.ok(), "specialized architecture parses");
  if (specialized.ok()) {
    auto compiled = avant::compile_architecture(specialized.value());
    expect(compiled.ok() && compiled.value().executable &&
               compiled.value().processing_units.front().backend ==
                   "cpu-kernel",
           "specialized attention unit compiles on the CPU kernel backend");
    if (compiled.ok()) {
      avant::DeviceExecutionRequest request;
      request.operation = "attention";
      request.dtype = "f64";
      request.matrix_size = 4;
      request.threads = 1;
      auto report = avant::execute_device(compiled.value(), request);
      expect(report.ok() && report.value().succeeded &&
                 report.value().processing_unit == "spu:0",
             "specialized attention unit executes a real workload");
    }
  }

  const std::string gpu_spec = R"({
    "schema": "avant.architecture/v1",
    "id": "software-gpu-test",
    "kind": "software_gpu",
    "provenance": "software",
    "backend": "cpu-matmul",
    "processing_units": [
      {"id": "tpu:0", "kind": "tensor", "count": 1, "threads": 1,
       "operations": ["matmul"], "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "host:staging", "domain": "host_ram", "bytes": 8388608,
       "alignment": 64, "local": true}
    ],
    "interconnects": [
      {"id": "link:host", "from": "tpu:0", "to": "host:staging",
       "mechanism": "host_memcpy", "local": true}
    ],
    "queues": [{"id": "queue:dispatch", "depth": 1, "policy": "fifo"}]
  })";
  auto gpu_parsed = avant::parse_architecture(gpu_spec);
  expect(gpu_parsed.ok(), "software GPU architecture parses");
  if (gpu_parsed.ok()) {
    auto gpu = avant::compile_architecture(gpu_parsed.value());
    expect(gpu.ok() && gpu.value().executable &&
               gpu.value().software_emulation &&
               gpu.value().execution_class == "cpu",
           "software GPU compiles as CPU-backed software execution");
    if (gpu.ok()) {
      avant::DeviceExecutionRequest request;
      request.matrix_size = 32;
      auto report = avant::execute_device(gpu.value(), request);
      expect(report.ok() && report.value().succeeded,
             "software GPU executes a real workload");
      if (report.ok()) {
        expect(report.value().device_kind == "software_gpu" &&
                   report.value().provenance == "software" &&
                   report.value().software_emulation &&
                   report.value().execution_class == "cpu",
               "software GPU execution is reported honestly");
        bool warns = false;
        for (const auto& warning : report.value().warnings) {
          if (warning.find("not physical GPU acceleration") !=
              std::string::npos) {
            warns = true;
          }
        }
        expect(warns, "software GPU warning explicitly denies GPU acceleration");
      }
    }
  }

  const std::string invalid_unit = R"({
    "schema": "avant.architecture/v1",
    "id": "invalid-vector-test",
    "kind": "cpu",
    "processing_units": [
      {"id": "vpu:0", "kind": "vector", "count": 1, "threads": 1,
       "operations": ["matmul"], "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 8388608}
    ],
    "interconnects": [
      {"id": "link:host", "from": "vpu:0", "to": "host:0"}
    ],
    "queues": [{"id": "queue:0"}]
  })";
  auto invalid_parsed = avant::parse_architecture(invalid_unit);
  expect(invalid_parsed.ok(), "invalid-unit architecture parses");
  if (invalid_parsed.ok()) {
    auto invalid = avant::compile_architecture(invalid_parsed.value());
    expect(invalid.ok() && !invalid.value().executable,
           "unsupported processing unit is rejected as non-executable");
    if (invalid.ok()) {
      expect(invalid.value().state == avant::DeviceState::unavailable,
             "rejected architecture is unavailable");
      expect(!invalid.value().processing_units.front().executable,
             "unsupported unit cannot be marked executable");
      avant::DeviceRegistry registry;
      expect(registry.register_device(invalid.value()).ok(),
             "non-executable device may be registered for diagnostics");
      avant::DeviceExecutionRequest request;
      auto report = avant::execute_device(registry, "invalid-vector-test", request);
      expect(!report.ok() &&
                 report.status().code() == avant::StatusCode::unsupported,
             "non-executable device cannot execute");
    }
  }

  auto physical_gpu = avant::parse_architecture(R"({
    "schema": "avant.architecture/v1",
    "id": "physical-gpu-test",
    "kind": "gpu",
    "provenance": "physical",
    "processing_units": [
      {"id": "gpu:0", "kind": "matrix", "operations": ["matmul"],
       "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "vram:0", "domain": "device_memory", "bytes": 8388608}
    ],
    "interconnects": [
      {"id": "link:vram", "from": "gpu:0", "to": "vram:0"}
    ],
    "queues": [{"id": "queue:0"}]
  })");
  expect(physical_gpu.ok(), "physical GPU request parses");
  if (physical_gpu.ok()) {
    auto compiled = avant::compile_architecture(physical_gpu.value());
    expect(compiled.ok() && !compiled.value().executable,
           "physical GPU request is rejected");
  }

  auto cuda = avant::parse_architecture(R"({
    "schema": "avant.architecture/v1",
    "id": "cuda-test",
    "kind": "cpu",
    "backend": "cuda",
    "processing_units": [
      {"id": "mpu:0", "kind": "matrix", "operations": ["matmul"],
       "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 8388608}
    ],
    "interconnects": [
      {"id": "link:host", "from": "mpu:0", "to": "host:0"}
    ],
    "queues": [{"id": "queue:0"}]
  })");
  expect(cuda.ok(), "unsupported backend request parses");
  if (cuda.ok()) {
    auto compiled = avant::compile_architecture(cuda.value());
    expect(compiled.ok() && !compiled.value().executable,
           "unsupported backend mapping is rejected");
  }

  auto overcommit = avant::parse_architecture(R"({
    "schema": "avant.architecture/v1",
    "id": "overcommit-test",
    "kind": "cpu",
    "processing_units": [
      {"id": "mpu:0", "kind": "matrix", "operations": ["matmul"],
       "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 109951162777600}
    ],
    "interconnects": [
      {"id": "link:host", "from": "mpu:0", "to": "host:0"}
    ],
    "queues": [{"id": "queue:0"}]
  })");
  expect(overcommit.ok(), "overcommit architecture parses");
  if (overcommit.ok()) {
    auto compiled = avant::compile_architecture(overcommit.value());
    expect(compiled.ok() && !compiled.value().executable,
           "memory overcommit is rejected");
  }

  auto async_link = avant::parse_architecture(R"({
    "schema": "avant.architecture/v1",
    "id": "async-link-test",
    "kind": "cpu",
    "processing_units": [
      {"id": "mpu:0", "kind": "matrix", "operations": ["matmul"],
       "dtypes": ["uint64"]}
    ],
    "memory_spaces": [
      {"id": "host:0", "domain": "host_ram", "bytes": 8388608}
    ],
    "interconnects": [
      {"id": "link:host", "from": "mpu:0", "to": "host:0",
       "synchronization": "asynchronous"}
    ],
    "queues": [{"id": "queue:0"}]
  })");
  expect(async_link.ok(), "asynchronous interconnect request parses");
  if (async_link.ok()) {
    auto compiled = avant::compile_architecture(async_link.value());
    expect(compiled.ok() && !compiled.value().executable,
           "asynchronous interconnect is rejected");
  }

  expect(!avant::parse_architecture(
              R"({"schema":"avant.architecture/v2"})")
              .ok(),
         "unknown architecture schema is rejected");
  expect(!avant::parse_architecture("{").ok(),
         "malformed architecture is rejected");
}

void test_profiles_and_builder() {
  const auto& profiles = avant::hardware_profiles();
  expect(profiles.size() >= 4, "hardware profile registry has four profiles");
  expect(avant::find_hardware_profile("general") != nullptr,
         "general profile is registered");
  expect(avant::find_hardware_profile("training") != nullptr,
         "training profile is registered");
  expect(avant::find_hardware_profile("missing") == nullptr,
         "unknown profile is not found");

  avant::HardwareProfileReport profile_report;
  profile_report.schema = std::string(avant::kProfileSchema);
  profile_report.profiles = profiles;
  const std::string profile_json = avant::to_json(profile_report);
  expect(profile_json.find("\"avant.profile/v1\"") != std::string::npos,
         "profile JSON contains its schema");
  expect(avant::json::parse(profile_json).ok(),
         "profile JSON parses as valid JSON");

  const std::string custom_document = R"({
    "schema": "avant.profile/v1",
    "profile": {
      "id": "custom-inference",
      "category": "inference",
      "requirements": {
        "cpu_cores": 1,
        "ram_bytes": 67108864,
        "operations": ["matmul"],
        "dtypes": ["uint64"]
      }
    }
  })";
  auto custom = avant::parse_hardware_profile(custom_document);
  expect(custom.ok() && custom.value().id == "custom-inference",
         "declarative profile document parses");
  expect(!avant::parse_hardware_profile(
              R"({"schema":"avant.profile/v2","profile":{}})")
              .ok(),
         "unknown profile schema is rejected");
  expect(!avant::parse_hardware_profile(
              R"({"schema":"avant.profile/v1","profile":{"id":"x","category":"inference"}})")
              .ok(),
         "profile without requirements is rejected");

  avant::HardwareBuildRequest general;
  auto built = avant::build_hardware(general);
  expect(built.ok(), "general build returns a result");
  if (built.ok()) {
    expect(built.value().feasible &&
               built.value().selected_device == "cpu:0" &&
               built.value().selected_backend == "cpu-matmul",
           "general profile builds a CPU configuration");
    bool configured = false;
    bool gpu_unavailable = false;
    for (const auto& device : built.value().devices) {
      if (device.id == "cpu:0") {
        configured = device.state == avant::DeviceState::configured &&
                     device.profile_id == "general";
      }
      if (device.id == "gpu:0") {
        gpu_unavailable = !device.executable;
      }
    }
    expect(configured, "builder marks cpu:0 configured for the profile");
    expect(gpu_unavailable, "builder keeps gpu:0 unavailable");
    const std::string build_json = avant::to_json(built.value());
    expect(build_json.find("\"avant.build/v1\"") != std::string::npos,
           "build JSON contains its schema");
    expect(avant::json::parse(build_json).ok(),
           "build JSON parses as valid JSON");
  }

  avant::HardwareBuildRequest training;
  training.profile_id = "training";
  auto rejected = avant::build_hardware(training);
  expect(rejected.ok() && !rejected.value().feasible,
         "training profile is rejected without a GPU backend");
  if (rejected.ok()) {
    bool explains_gpu = false;
    bool explains_vram = false;
    for (const auto& reason : rejected.value().reasons) {
      if (reason.find("GPU") != std::string::npos) {
        explains_gpu = true;
      }
      if (reason.find("VRAM") != std::string::npos) {
        explains_vram = true;
      }
    }
    expect(explains_gpu && explains_vram,
           "training rejection explains GPU and VRAM limits");
  }

  avant::HardwareBuildRequest gpu;
  gpu.gpu_count = 1;
  auto gpu_result = avant::build_hardware(gpu);
  expect(gpu_result.ok() && !gpu_result.value().feasible,
         "explicit GPU build is rejected");

  avant::HardwareBuildRequest unsupported_operation;
  unsupported_operation.operations = {"unknown-op"};
  auto operation_result = avant::build_hardware(unsupported_operation);
  expect(operation_result.ok() && !operation_result.value().feasible,
         "unknown operation is rejected");

  avant::HardwareBuildRequest unsupported_dtype;
  unsupported_dtype.dtypes = {"bf16"};
  auto dtype_result = avant::build_hardware(unsupported_dtype);
  expect(dtype_result.ok() && !dtype_result.value().feasible,
         "unsupported dtype is rejected");

  avant::HardwareBuildRequest float_matmul;
  float_matmul.operations = {"matmul"};
  float_matmul.dtypes = {"f64"};
  auto float_built = avant::build_hardware(float_matmul);
  expect(float_built.ok() && float_built.value().feasible &&
             float_built.value().selected_backend == "cpu-kernel",
         "builder selects cpu-kernel for non-uint64 matmul");

  avant::HardwareBuildRequest custom_request;
  custom_request.profile = custom.value();
  auto custom_built = avant::build_hardware(custom_request);
  expect(custom_built.ok() && custom_built.value().feasible &&
             custom_built.value().profile_id == "custom-inference",
         "builder accepts a declarative custom profile");

  avant::HardwareBuildRequest missing;
  missing.profile_id = "missing";
  auto missing_result = avant::build_hardware(missing);
  expect(!missing_result.ok() &&
             missing_result.status().code() ==
                 avant::StatusCode::invalid_argument,
         "unknown profile reports invalid_argument");
}

void test_requests() {
  const std::string document = R"({
    "schema": "avant.request/v1",
    "workload": "cpu-matmul",
    "operation": "matmul",
    "framework": "native-library",
    "resources": {"cpu_cores": 2, "ram_mb": 64, "gpu_count": 0, "vram_bytes": 0},
    "unknown_additive": {"ignored": true}
  })";
  auto parsed = avant::parse_request(document);
  expect(parsed.ok(), "valid avant.request/v1 parses");
  if (parsed.ok()) {
    expect(parsed.value().workload == "cpu-matmul" &&
               parsed.value().operation == "matmul" &&
               parsed.value().framework == "native-library" &&
               parsed.value().cpu_cores == 2 &&
               parsed.value().ram_bytes == 64ULL * 1024ULL * 1024ULL,
           "request document keeps fields and converts ram_mb");
    const std::string round_trip = avant::to_json(parsed.value());
    auto reparsed = avant::parse_request(round_trip);
    expect(reparsed.ok(), "serialized request parses again");
    if (reparsed.ok()) {
      expect(reparsed.value().workload == parsed.value().workload &&
                 reparsed.value().ram_bytes == parsed.value().ram_bytes,
             "request round-trip is stable");
    }
  }
  expect(!avant::parse_request(
              R"({"schema":"avant.request/v2","resources":{"cpu_cores":1,"ram_bytes":1}})")
              .ok(),
         "unknown request schema is rejected");
  expect(!avant::parse_request(
              R"({"schema":"avant.request/v1","resources":{"ram_bytes":1}})")
              .ok(),
         "missing cpu_cores is rejected");
  expect(!avant::parse_request(
              R"({"schema":"avant.request/v1","resources":{"cpu_cores":1.5,"ram_bytes":1}})")
              .ok(),
         "fractional cpu_cores is rejected");
  expect(!avant::parse_request(
              R"({"schema":"avant.request/v1","resources":{"cpu_cores":1}})")
              .ok(),
         "missing RAM is rejected");
  expect(!avant::parse_request(
              R"({"schema":"avant.request/v1","resources":{"cpu_cores":1,"ram_bytes":1,"ram_mb":1}})")
              .ok(),
         "conflicting RAM units are rejected");
  auto vram_mb = avant::parse_request(
      R"({"schema":"avant.request/v1","resources":{"cpu_cores":1,"ram_mb":1,"vram_mb":2}})");
  expect(vram_mb.ok() && vram_mb.value().vram_bytes == 2ULL * 1024ULL * 1024ULL,
         "request vram_mb converts to bytes");
  auto vram_gb = avant::parse_request(
      R"({"schema":"avant.request/v1","resources":{"cpu_cores":1,"ram_mb":1,"vram_gb":2}})");
  expect(vram_gb.ok() &&
             vram_gb.value().vram_bytes == 2ULL * 1024ULL * 1024ULL * 1024ULL,
         "request vram_gb converts to bytes");
  expect(!avant::parse_request(
              R"({"schema":"avant.request/v1","resources":{"cpu_cores":1,"ram_mb":1,"vram_bytes":1,"vram_mb":1}})")
              .ok(),
         "conflicting VRAM units are rejected");
  expect(!avant::parse_request("{").ok(), "malformed request is rejected");
}

void test_evolution_engine() {
  avant::EvolutionRequest request;
  request.workload = "inference";
  request.matrix_size = 32;
  request.target_threads = 2;
  auto analysis = avant::analyze_workload(request);
  expect(analysis.ok(), "workload analysis succeeds");
  if (analysis.ok()) {
    expect(analysis.value().operation_executable,
           "matmul/uint64 is executable for evolution");
    expect(analysis.value().working_set_bytes > 0,
           "workload analysis estimates a working set");
    expect(!analysis.value().observations.empty(),
           "workload analysis explains its assumptions");
    const auto candidates = avant::generate_candidates(analysis.value());
    expect(candidates.size() >= 3, "evolution generates multiple candidates");
    bool has_reference = false;
    bool has_parallel = false;
    bool has_tensor = false;
    for (const auto& candidate : candidates) {
      has_reference = has_reference || candidate.id == "reference-serial";
      has_parallel = has_parallel || candidate.id == "parallel-cpu";
      has_tensor = has_tensor || candidate.id == "tensor-software-gpu";
      expect(!candidate.id.empty() && !candidate.strategy.empty(),
             "candidate has id and strategy");
      expect(candidate.spec.schema == avant::kArchitectureSchema,
             "candidate uses the architecture schema");
    }
    expect(has_reference, "candidate space includes a serial reference");
    expect(has_parallel, "candidate space includes a parallel CPU candidate");
    expect(has_tensor, "candidate space includes a software tensor candidate");

    const auto defaults = avant::generate_default_candidates(analysis.value());
    expect(!defaults.empty() && defaults.front().mutation == "base",
           "default candidate wrapper labels the reference mutation");
    bool default_mutations = true;
    for (const auto& candidate : defaults) {
      default_mutations = default_mutations && !candidate.mutation.empty();
    }
    expect(default_mutations,
           "default candidate wrapper labels every mutation");

    avant::EvolutionSearchSpace search;
    search.max_candidates = 6;
    search.thread_options = {1, 2};
    search.unit_options = {1, 2};
    search.queue_depth_options = {1, 4};
    const auto mutated =
        avant::generate_candidates(analysis.value(), search);
    expect(mutated.size() == 6,
           "bounded search honors the candidate limit");
    bool has_two_units = false;
    bool has_depth_four = false;
    for (const auto& candidate : mutated) {
      expect(!candidate.mutation.empty(),
             "mutated candidate describes its mutation");
      has_two_units = has_two_units ||
                      candidate.mutation.find("units=2") != std::string::npos;
      has_depth_four =
          has_depth_four ||
          candidate.mutation.find("queue_depth=4") != std::string::npos;
    }
    expect(has_two_units && has_depth_four,
           "mutations cover unit count and queue depth axes");

    auto no_software = analysis.value();
    avant::EvolutionSearchSpace filtered;
    filtered.max_candidates = 4;
    filtered.thread_options = {1, 2};
    filtered.include_software_gpu = false;
    const auto filtered_candidates =
        avant::generate_candidates(no_software, filtered);
    bool filtered_tensor = false;
    for (const auto& candidate : filtered_candidates) {
      filtered_tensor = filtered_tensor || candidate.spec.kind == "software_gpu";
    }
    expect(!filtered_tensor,
           "search flags can exclude software GPU candidates");
  }

  auto memory_request = request;
  memory_request.workload = "memory-intensive";
  auto memory_analysis = avant::analyze_workload(memory_request);
  expect(memory_analysis.ok(), "memory-intensive workload analysis succeeds");
  if (memory_analysis.ok()) {
    const auto memory_candidates =
        avant::generate_candidates(memory_analysis.value());
    bool has_hierarchical = false;
    for (const auto& candidate : memory_candidates) {
      has_hierarchical =
          has_hierarchical || candidate.id == "hierarchical-host";
    }
    expect(has_hierarchical,
           "memory-intensive candidate space includes a hierarchy probe");
  }

  auto report = avant::evolve_architecture(request);
  expect(report.ok(), "architecture evolution succeeds");
  if (report.ok()) {
    expect(report.value().schema == avant::kEvolutionSchema,
           "evolution report uses avant.evolution/v1");
    expect(report.value().maturity == "experimental",
           "evolution report is labeled experimental");
    expect(!report.value().candidates.empty(),
           "evolution reports candidate measurements");
    expect(!report.value().recommended_candidate.empty(),
           "evolution recommends a measured candidate");
    expect(report.value().recommendation_speedup >= 1.0,
           "recommended candidate is not slower than the serial reference");
    expect(report.value().requires_user_approval && !report.value().applied,
           "evolution never applies a recommendation without user approval");
    expect(report.value().selection.candidate.empty() &&
               !report.value().selection.applied &&
               report.value().selection.requires_user_approval,
           "recommendation stays separate from explicit selection");
    bool any_success = false;
    for (const auto& candidate : report.value().candidates) {
      any_success = any_success || candidate.succeeded;
      if (candidate.succeeded) {
        expect(candidate.wall_time_us > 0,
               "successful candidate reports measured wall time");
        expect(candidate.working_set_bytes > 0,
               "successful candidate reports a working set");
        expect(candidate.node_count > 0,
               "successful candidate reports executed graph nodes");
      }
    }
    expect(any_success, "at least one candidate executes successfully");
    expect(!report.value().bottlenecks.empty(),
           "evolution reports bottlenecks");
    expect(!report.value().limitations.empty(),
           "evolution states its limitations");
    const std::string json = avant::to_json(report.value());
    expect(json.find("\"schema\": \"avant.evolution/v1\"") !=
               std::string::npos,
           "evolution JSON includes the schema");
    expect(json.find("\"maturity\": \"experimental\"") !=
               std::string::npos,
           "evolution JSON labels maturity");
    expect(json.find("\"selection\": {") != std::string::npos,
           "evolution JSON exposes selection separately");
  }

  avant::EvolutionRequest custom = request;
  custom.search.max_candidates = 5;
  custom.search.thread_options = {1, 2};
  custom.search.unit_options = {1, 2};
  custom.search.queue_depth_options = {1, 4};
  auto custom_report = avant::evolve_architecture(custom);
  expect(custom_report.ok(), "configurable evolution succeeds");
  if (custom_report.ok()) {
    expect(custom_report.value().search.max_candidates == 5 &&
               custom_report.value().search.unit_options.size() == 2,
           "report preserves the requested search space");
    expect(!custom_report.value().mutations.empty(),
           "report lists generated mutations");
    const std::string custom_json = avant::to_json(custom_report.value());
    expect(custom_json.find("\"search\": {") != std::string::npos &&
               custom_json.find("\"mutations\":") != std::string::npos,
           "evolution JSON exposes search space and mutations");
  }

  avant::EvolutionRequest unsupported;
  unsupported.workload = "attention";
  unsupported.operation = "unknown-op";
  unsupported.matrix_size = 32;
  unsupported.target_threads = 1;
  auto rejected = avant::evolve_architecture(unsupported);
  expect(rejected.ok(), "unsupported operation still produces a report");
  if (rejected.ok()) {
    expect(rejected.value().recommended_candidate.empty(),
           "unsupported operation recommends no architecture");
    bool any_success = false;
    for (const auto& candidate : rejected.value().candidates) {
      any_success = any_success || candidate.succeeded;
    }
    expect(!any_success, "unsupported operation executes no candidate");
    expect(!rejected.value().bottlenecks.empty(),
           "unsupported operation reports a bottleneck");
    if (!rejected.value().bottlenecks.empty()) {
      expect(rejected.value().bottlenecks.front().category == "operation",
             "unsupported operation reports the operation bottleneck");
    }
  }

  avant::EvolutionRequest invalid;
  invalid.matrix_size = 1;
  expect(!avant::analyze_workload(invalid).ok(),
         "evolution rejects an invalid matrix size");
}

std::string read_fixture(std::string_view name) {
  const std::string path =
      std::string(AVANT_TEST_SOURCE_DIR) + "/fixtures/" + std::string(name);
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return {};
  }
  return std::string(std::istreambuf_iterator<char>(input),
                     std::istreambuf_iterator<char>());
}

void test_ahr_engine() {
  const std::string machine_text = read_fixture("ahr-machine-v1.json");
  expect(!machine_text.empty(), "AHNR fixture is readable");

  auto spec = avant::ahr::parse_machine_spec(machine_text);
  expect(spec.ok(), "AHNR machine document parses");
  if (!spec.ok()) {
    return;
  }
  expect(spec.value().id == "ahr:cpu-small", "AHNR machine id is preserved");
  expect(spec.value().cpu_units.size() == 1,
         "AHNR machine declares one CPU unit");
  expect(spec.value().storage.size() == 1,
         "AHNR machine declares a storage device");
  const std::string spec_json = avant::ahr::to_json(spec.value());
  expect(spec_json.find("avant.ahr/v1") != std::string::npos,
         "AHNR spec serializes its schema");

  avant::CpuInfo zero_quota;
  zero_quota.architecture = "test";
  zero_quota.logical_cores = 4;
  zero_quota.affinity_cores = 4;
  zero_quota.effective_cores = 0.0;
  zero_quota.cpu_quota_limited = true;
  zero_quota.cpu_limit_source = "test-cgroup";
  zero_quota.host_memory.total_known = true;
  zero_quota.host_memory.available_known = true;
  zero_quota.host_memory.total_bytes = 1024ULL * 1024ULL * 1024ULL;
  zero_quota.host_memory.available_bytes = 1024ULL * 1024ULL * 1024ULL;
  zero_quota.host_memory.effective_total_bytes = 1024ULL * 1024ULL * 1024ULL;
  zero_quota.host_memory.effective_available_bytes =
      1024ULL * 1024ULL * 1024ULL;
  avant::ahr::MachineSpec zero_quota_spec;
  zero_quota_spec.id = "ahr:zero-quota";
  zero_quota_spec.cpu_units.push_back(avant::ahr::CpuUnitSpec{});
  zero_quota_spec.memory_spaces.push_back(avant::ahr::MemorySpaceSpec{});
  zero_quota_spec.memory_spaces.front().bytes = 1024ULL * 1024ULL;
  auto zero_quota_report =
      avant::ahr::validate_machine_spec(zero_quota_spec, zero_quota);
  expect(zero_quota_report.ok() && !zero_quota_report.value().valid,
         "AHNR rejects a zero effective CPU quota");
  if (zero_quota_report.ok()) {
    bool quota_error = false;
    for (const auto& error : zero_quota_report.value().errors) {
      quota_error = quota_error || error.code == "host.cpu_unknown";
    }
    expect(quota_error,
           "AHNR zero-quota rejection names the measured CPU capacity");
  }

  std::string measured_text = machine_text;
  const std::string declared = "\"provenance\": \"declared\"";
  measured_text.replace(measured_text.find(declared), declared.size(),
                        "\"provenance\": \"measured\"");
  expect(!avant::ahr::parse_machine_spec(measured_text).ok(),
         "artificial memory cannot claim measured provenance");

  auto validation = avant::ahr::validate_machine_spec(spec.value());
  expect(validation.ok(), "AHNR validation runs against measured host");
  if (validation.ok()) {
    const auto& report = validation.value();
    expect(report.valid, "AHNR CPU machine validates");
    expect(report.capacity.host.logical_cores > 0,
           "AHNR reports measured physical cores");
    expect(report.capacity.artificial.vcpus == 8,
           "AHNR reports configured vCPUs");
    expect(report.capacity.backed.worker_threads >= 1,
           "AHNR reports backed worker threads");
    expect(report.capacity.backed.worker_threads <= 2,
           "AHNR never backs more threads than requested");
    expect(report.capacity.artificial.memory_bytes == 67108864,
           "AHNR reports artificial memory");
    expect(report.capacity.backed.memory_bytes ==
               report.capacity.artificial.memory_bytes,
           "fully backed memory matches configured memory");
    expect(report.capacity.unavailable.memory_bytes == 0,
           "fully backed memory reports no unavailable bytes");
    expect(report.capacity.unavailable.storage_bytes == 1073741824,
           "declarative storage is reported as unavailable");
    bool storage_warning = false;
    for (const auto& warning : report.warnings) {
      storage_warning = storage_warning || warning.code == "storage.declarative";
    }
    expect(storage_warning, "declarative storage emits a warning");
    const std::string json = avant::ahr::to_json(report);
    expect(json.find("avant.ahr-validation/v1") != std::string::npos,
           "AHNR validation JSON uses its schema");
    expect(json.find("avant.ahr-capacity/v1") != std::string::npos,
           "AHNR capacity is versioned");
  }

  auto build = avant::ahr::build_machine(spec.value());
  expect(build.ok(), "AHNR CPU machine builds");
  if (build.ok()) {
    expect(build.value().accepted, "AHNR CPU machine is accepted");
    expect(build.value().device.executable,
           "AHNR CPU machine compiles to an executable device");
    expect(build.value().device.kind == "cpu",
           "AHNR CPU machine compiles as a CPU device");
    expect(build.value().device.worker_threads >= 1,
           "compiled AHNR machine exposes worker threads");
    const std::string json = avant::ahr::to_json(build.value());
    expect(json.find("avant.ahr-build/v1") != std::string::npos,
           "AHNR build JSON uses its schema");
    expect(json.find("\"accepted\": true") != std::string::npos,
           "AHNR build JSON reports acceptance");

    avant::DeviceExecutionRequest request;
    request.matrix_size = 16;
    request.threads = 1;
    auto execution = avant::ahr::execute_machine(build.value(), request);
    expect(execution.ok(), "AHNR machine executes a request");
    if (execution.ok()) {
      expect(execution.value().succeeded,
             "AHNR machine execution succeeds");
      expect(execution.value().wall_time_us > 0,
             "AHNR execution reports measured wall time");
    }
  }

  const std::string million_text =
      read_fixture("ahr-machine-million-units.json");
  auto million_spec = avant::ahr::parse_machine_spec(million_text);
  expect(million_spec.ok(), "large logical AHNR document parses");
  if (million_spec.ok()) {
    expect(million_spec.value().cpu_units[0].logical_units == 1000000,
           "logical unit quantity is preserved");
    auto million_build = avant::ahr::build_machine(million_spec.value());
    expect(million_build.ok(), "large logical AHNR machine builds");
    if (million_build.ok()) {
      expect(million_build.value().accepted,
             "large logical AHNR machine is accepted");
      const auto& capacity =
          million_build.value().validation.capacity;
      expect(capacity.artificial.logical_units == 1000000,
             "capacity reports logical unit quantity");
      expect(capacity.artificial.vcpus == 4000000,
             "vCPU capacity scales with logical units");
      expect(capacity.artificial.requested_worker_threads == 1,
             "logical quantity does not multiply worker threads");
      expect(capacity.backed.worker_threads == 1,
             "one worker backs the aggregate group");
      expect(million_build.value().device.worker_threads == 1,
             "compiled aggregate uses one worker");
      expect(million_build.value().device.processing_units.size() == 1,
             "one group represents one million logical units");
      expect(million_build.value().device.processing_units[0].logical_units ==
                 1000000,
             "compiled group preserves logical quantity");
      const std::string json = avant::ahr::to_json(million_build.value());
      expect(json.find("\"logical_units\": 1000000") != std::string::npos,
             "build JSON exposes logical quantity");
    }
  }

  const std::string gpu_text =
      read_fixture("ahr-machine-software-gpu-v1.json");
  auto gpu_spec = avant::ahr::parse_machine_spec(gpu_text);
  expect(gpu_spec.ok(), "software-GPU AHNR document parses");
  if (gpu_spec.ok()) {
    auto gpu_build = avant::ahr::build_machine(gpu_spec.value());
    expect(gpu_build.ok(), "software-GPU AHNR machine builds");
    if (gpu_build.ok()) {
      expect(gpu_build.value().accepted,
             "software-GPU AHNR machine is accepted");
      expect(gpu_build.value().device.software_emulation,
             "software GPU is labelled software emulation");
      expect(gpu_build.value().validation.capacity.execution
                 .software_emulation,
             "capacity report labels software GPU emulation");
      expect(gpu_build.value().validation.capacity.artificial.vram_bytes ==
                 33554432,
             "configured VRAM is reported as artificial capacity");
      expect(gpu_build.value().validation.capacity.backed.vram_bytes > 0,
             "software VRAM is host-backed and reported as backed");
      bool vram_limitation = false;
      for (const auto& limitation : gpu_build.value().limitations) {
        vram_limitation =
            vram_limitation ||
            limitation.find("host-backed software emulation") !=
                std::string::npos;
      }
      expect(vram_limitation,
             "software VRAM states its host-backed limitation");

      avant::DeviceExecutionRequest request;
      request.matrix_size = 16;
      request.threads = 1;
      auto execution =
          avant::ahr::execute_machine(gpu_build.value(), request);
      expect(execution.ok() && execution.value().succeeded,
             "software-GPU AHNR machine executes");
      if (execution.ok()) {
        expect(execution.value().software_emulation,
               "software-GPU execution is labelled software emulation");
      }
    }
  }

  const std::string overcommit_text =
      read_fixture("ahr-machine-overcommit-v1.json");
  auto overcommit_spec = avant::ahr::parse_machine_spec(overcommit_text);
  expect(overcommit_spec.ok(), "overcommit AHNR document parses");
  if (overcommit_spec.ok()) {
    auto overcommit_build = avant::ahr::build_machine(overcommit_spec.value());
    expect(overcommit_build.ok(), "overcommit AHNR machine builds");
    if (overcommit_build.ok()) {
      const auto& report = overcommit_build.value().validation;
      expect(overcommit_build.value().accepted,
             "explicit overcommit is accepted");
      expect(report.capacity.overcommit_enabled,
             "overcommit policy is reported");
      expect(report.capacity.artificial.memory_bytes == 1099511627776ULL,
             "overcommit preserves configured memory");
      expect(report.capacity.backed.memory_bytes <=
                 report.capacity.host.memory_available_bytes,
             "backed memory never exceeds measured availability");
      expect(report.capacity.unavailable.memory_bytes > 0,
             "overcommit reports unbacked memory separately");
      expect(report.capacity.artificial.vcpus == 64,
             "virtual CPU count is preserved");
      expect(report.capacity.backed.worker_threads <=
                 report.capacity.artificial.requested_worker_threads,
             "virtual CPUs do not inflate physical execution threads");
      expect(!overcommit_build.value().device.memory_spaces.empty() &&
                 overcommit_build.value().device.memory_spaces.front().bytes ==
                     report.capacity.backed.memory_bytes,
             "compiled memory is clamped to backed capacity");

      avant::DeviceExecutionRequest request;
      request.matrix_size = 16;
      request.threads = 1;
      auto execution =
          avant::ahr::execute_machine(overcommit_build.value(), request);
      expect(execution.ok() && execution.value().succeeded,
             "overcommitted machine executes within backed limits");
      if (execution.ok()) {
#if defined(__linux__)
        expect(execution.value().peak_rss_bytes > 0,
               "AHNR execution reports measured peak RSS");
#endif
        expect(execution.value().memory_domain == "host_ram",
               "AHNR execution reports its host memory domain");
        expect(!execution.value().reservation_acquired,
               "AHNR graph execution does not claim a reservation it did not "
               "acquire");
        bool advisory = false;
        for (const auto& warning : execution.value().warnings) {
          advisory =
              advisory || warning.find("advisory") != std::string::npos;
        }
        expect(advisory,
               "AHNR execution explains the advisory reservation state");
      }
    }
  }

  const std::string reject_text =
      read_fixture("ahr-machine-overcommit-reject.json");
  auto reject_spec = avant::ahr::parse_machine_spec(reject_text);
  expect(reject_spec.ok(), "rejected-overcommit document parses");
  if (reject_spec.ok()) {
    auto reject_build = avant::ahr::build_machine(reject_spec.value());
    expect(reject_build.ok(), "rejected-overcommit analysis completes");
    if (reject_build.ok()) {
      expect(!reject_build.value().accepted,
             "unbacked memory is rejected without a policy");
      bool found = false;
      for (const auto& error : reject_build.value().validation.errors) {
        found = found || error.code == "memory.overcommit_rejected";
      }
      expect(found, "unbacked memory reports the overcommit policy error");
    }
  }

  const std::string physical_gpu_text =
      read_fixture("ahr-machine-physical-gpu-v1.json");
  auto physical_gpu_spec =
      avant::ahr::parse_machine_spec(physical_gpu_text);
  expect(physical_gpu_spec.ok(), "physical-GPU AHNR document parses");
  if (physical_gpu_spec.ok()) {
    auto physical_build =
        avant::ahr::build_machine(physical_gpu_spec.value());
    expect(physical_build.ok(), "physical-GPU analysis completes");
    if (physical_build.ok()) {
      expect(!physical_build.value().accepted,
             "physical GPU construction is rejected");
      bool unsupported = false;
      for (const auto& error : physical_build.value().validation.errors) {
        unsupported =
            unsupported || error.code == "gpu.physical_unsupported" ||
            error.code == "gpu.backend_unsupported";
      }
      expect(unsupported, "physical GPU rejection names the unsupported path");
    }
  }

  const std::string invalid_unit_text =
      read_fixture("ahr-machine-invalid-unit-v1.json");
  auto invalid_unit_spec =
      avant::ahr::parse_machine_spec(invalid_unit_text);
  expect(invalid_unit_spec.ok(), "invalid-unit AHNR document parses");
  if (invalid_unit_spec.ok()) {
    auto invalid_build =
        avant::ahr::build_machine(invalid_unit_spec.value());
    expect(invalid_build.ok(), "invalid-unit analysis completes");
    if (invalid_build.ok()) {
      expect(!invalid_build.value().accepted,
             "unknown processing-unit kind is rejected");
    }
  }

  const std::string storage_text =
      read_fixture("ahr-machine-storage-required-v1.json");
  auto storage_spec = avant::ahr::parse_machine_spec(storage_text);
  expect(storage_spec.ok(), "storage AHNR document parses");
  if (storage_spec.ok()) {
    auto storage_build = avant::ahr::build_machine(storage_spec.value());
    expect(storage_build.ok(), "storage analysis completes");
    if (storage_build.ok()) {
      expect(!storage_build.value().accepted,
             "required storage without backing is rejected");
    }
  }

  auto bad_schema = avant::ahr::parse_machine_spec(
      R"({"schema":"avant.ahr/v2","id":"x","cpu":{"units":[{"id":"c"}]},"memory":{"spaces":[{"id":"m","bytes":1}]}})");
  expect(!bad_schema.ok() &&
             bad_schema.status().code() ==
                 avant::StatusCode::invalid_argument,
         "unknown AHNR schema is rejected");

  auto unsupported_backend = avant::ahr::parse_machine_spec(
      R"({"schema":"avant.ahr/v1","id":"ahr:bad-backend","backend":"cuda","cpu":{"units":[{"id":"cpu:0","kind":"matrix","vcpus":1,"threads":1,"operations":["matmul"],"dtypes":["uint64"]}]},"memory":{"spaces":[{"id":"ram:0","domain":"host_ram","bytes":1048576}]}})");
  expect(unsupported_backend.ok(), "unsupported-backend document parses");
  if (unsupported_backend.ok()) {
    auto unsupported_build =
        avant::ahr::build_machine(unsupported_backend.value());
    expect(unsupported_build.ok(), "unsupported-backend analysis completes");
    if (unsupported_build.ok()) {
      expect(!unsupported_build.value().accepted,
             "unsupported execution backend is rejected");
      bool found = false;
      for (const auto& error : unsupported_build.value().validation.errors) {
        found = found || error.code == "backend.unavailable";
      }
      expect(found, "unsupported backend reports its capability error");
    }
  }

  auto zero_logical = avant::ahr::parse_machine_spec(
      R"({"schema":"avant.ahr/v1","id":"ahr:zero-logical","cpu":{"units":[{"id":"cpu:0","kind":"matrix","logical_units":0,"vcpus":1,"threads":1,"operations":["matmul"],"dtypes":["uint64"]}]},"memory":{"spaces":[{"id":"ram:0","domain":"host_ram","bytes":1048576}]}})");
  expect(!zero_logical.ok(), "zero logical units are rejected");

  auto zero_vcpu = avant::ahr::parse_machine_spec(
      R"({"schema":"avant.ahr/v1","id":"ahr:zero-vcpu","cpu":{"units":[{"id":"cpu:0","kind":"matrix","vcpus":0,"threads":1,"operations":["matmul"],"dtypes":["uint64"]}]},"memory":{"spaces":[{"id":"ram:0","domain":"host_ram","bytes":1048576}]}})");
  expect(zero_vcpu.ok(), "zero-vCPU document parses");
  if (zero_vcpu.ok()) {
    auto zero_build = avant::ahr::build_machine(zero_vcpu.value());
    expect(zero_build.ok(), "zero-vCPU analysis completes");
    if (zero_build.ok()) {
      expect(!zero_build.value().accepted,
             "a CPU unit without virtual CPUs is rejected");
      bool found = false;
      for (const auto& error : zero_build.value().validation.errors) {
        found = found || error.code == "unit.vcpus";
      }
      expect(found, "zero-vCPU rejection names the vCPU field");
    }
  }

  auto request = avant::ahr::parse_execution_request(
      R"({"operation":"matmul","dtype":"uint64","matrix_size":8,"threads":1,"timeout_ms":10})");
  expect(request.ok() && request.value().operation == "matmul" &&
             request.value().matrix_size == 8 &&
             request.value().timeout_ms == 10,
         "AHNR execution request parses");
  expect(!avant::ahr::parse_execution_request(
              R"({"matrix_size":-1})")
              .ok(),
         "invalid AHNR execution request is rejected");
}

#ifdef AVANT_HAS_CAPI
void test_capi() {
  expect(avant_capi_abi_version() == AVANT_CAPI_ABI_VERSION,
         "C ABI version is exposed");
  expect(std::string(avant_capi_version_string()) == "0.5.0",
         "C ABI exposes the engine version");

  avant_error version_error{};
  version_error.struct_size = sizeof(version_error);
  version_error.abi_version = AVANT_CAPI_ABI_VERSION;
  char* version_json = nullptr;
  expect(avant_version_json(&version_json, &version_error) == AVANT_STATUS_OK &&
             version_json != nullptr,
         "C ABI exposes version JSON");
  if (version_json != nullptr) {
    expect(std::string(version_json).find("avant.version/v1") !=
               std::string::npos,
           "C ABI version JSON uses its schema");
    avant_string_free(version_json);
  }

  avant_error error{};
  error.struct_size = sizeof(avant_error);
  error.abi_version = AVANT_CAPI_ABI_VERSION;

  avant_engine* engine = nullptr;
  expect(avant_engine_create(&engine, &error) == AVANT_STATUS_OK &&
             engine != nullptr,
         "C ABI engine is created");
  if (engine == nullptr) {
    return;
  }

  avant_capabilities capabilities{};
  capabilities.struct_size = sizeof(capabilities);
  capabilities.abi_version = AVANT_CAPI_ABI_VERSION;
  expect(avant_engine_capabilities(engine, &capabilities, &error) ==
             AVANT_STATUS_OK,
         "C ABI structured capabilities are available");
  expect(capabilities.logical_cores > 0,
         "C ABI reports measured logical cores");
  expect(capabilities.memory_available_bytes > 0,
         "C ABI reports measured available memory");
  expect((capabilities.flags & AVANT_CAPABILITY_CPU) != 0,
         "C ABI reports the CPU capability");
  expect((capabilities.physical_gpu_count > 0) ==
             ((capabilities.flags & AVANT_CAPABILITY_PHYSICAL_GPU) != 0),
         "C ABI GPU count and capability flag agree");

  avant_capabilities mismatched{};
  mismatched.struct_size = sizeof(mismatched);
  mismatched.abi_version = 999;
  expect(avant_engine_capabilities(engine, &mismatched, &error) ==
             AVANT_STATUS_VERSION_MISMATCH,
         "C ABI rejects an ABI version mismatch");

  avant_capabilities too_small{};
  too_small.struct_size = sizeof(uint32_t);
  too_small.abi_version = AVANT_CAPI_ABI_VERSION;
  expect(avant_engine_capabilities(engine, &too_small, &error) ==
             AVANT_STATUS_INVALID_ARGUMENT,
         "C ABI rejects an undersized result struct");

  char* json = nullptr;
  expect(avant_engine_capabilities_json(engine, &json, &error) ==
                 AVANT_STATUS_OK &&
             json != nullptr,
         "C ABI capability JSON is produced");
  if (json != nullptr) {
    expect(std::string(json).find("avant.capabilities/v1") !=
               std::string::npos,
           "C ABI capability JSON is versioned");
    avant_string_free(json);
    json = nullptr;
  }

  char* devices_json = nullptr;
  expect(avant_engine_devices_json(engine, &devices_json, &error) ==
                 AVANT_STATUS_OK &&
             devices_json != nullptr,
         "C ABI device JSON is produced");
  if (devices_json != nullptr) {
    expect(std::string(devices_json).find("avant.device/v1") !=
               std::string::npos,
           "C ABI device JSON is versioned");
    avant_string_free(devices_json);
  }

  const std::string document = read_fixture("ahr-machine-v1.json");
  expect(avant_engine_validate_ahr_json(engine, document.data(),
                                        document.size(), &json,
                                        &error) == AVANT_STATUS_OK &&
             json != nullptr,
         "C ABI validates an AHNR document");
  if (json != nullptr) {
    expect(std::string(json).find("avant.ahr-validation/v1") !=
               std::string::npos,
           "C ABI validation report is versioned");
    expect(std::string(json).find("\"valid\": true") != std::string::npos,
           "C ABI validation report accepts a valid machine");
    avant_string_free(json);
    json = nullptr;
  }

  avant_machine* machine = nullptr;
  expect(avant_engine_build_ahr_json(engine, document.data(), document.size(),
                                     &machine, &json,
                                     &error) == AVANT_STATUS_OK &&
             machine != nullptr && json != nullptr,
         "C ABI builds an AHNR machine");
  if (json != nullptr) {
    expect(std::string(json).find("avant.ahr-build/v1") != std::string::npos,
           "C ABI build report is versioned");
    expect(std::string(json).find("\"accepted\": true") != std::string::npos,
           "C ABI build report accepts the machine");
    avant_string_free(json);
    json = nullptr;
  }

  if (machine != nullptr) {
    char* capacity = nullptr;
    expect(avant_machine_capacity_json(machine, &capacity, &error) ==
                 AVANT_STATUS_OK &&
               capacity != nullptr,
           "C ABI machine capacity is available");
    if (capacity != nullptr) {
      expect(std::string(capacity).find("avant.ahr-capacity/v1") !=
                 std::string::npos,
             "C ABI capacity report is versioned");
      avant_string_free(capacity);
    }

    char* report = nullptr;
    expect(avant_machine_report_json(machine, &report, &error) ==
                 AVANT_STATUS_OK &&
               report != nullptr,
           "C ABI machine report is available");
    if (report != nullptr) {
      avant_string_free(report);
    }

    char* execution = nullptr;
    expect(avant_machine_execute(machine, "matmul", "uint64", 16, 1, 0,
                                 &execution, &error) == AVANT_STATUS_OK &&
               execution != nullptr,
           "C ABI executes a machine operation");
    if (execution != nullptr) {
      expect(std::string(execution).find("avant.execution/v1") !=
                 std::string::npos,
             "C ABI execution report is versioned");
      expect(std::string(execution).find("\"succeeded\": true") !=
                 std::string::npos,
             "C ABI execution succeeds");
      avant_string_free(execution);
    }

    const std::string execution_document =
        R"({"operation":"matmul","dtype":"uint64","matrix_size":8,"threads":1})";
    execution = nullptr;
    expect(avant_machine_execute_json(machine, execution_document.data(),
                                      execution_document.size(), &execution,
                                      &error) == AVANT_STATUS_OK &&
               execution != nullptr,
           "C ABI executes a JSON request");
    if (execution != nullptr) {
      avant_string_free(execution);
    }
  }

  const std::string rejected_document =
      read_fixture("ahr-machine-physical-gpu-v1.json");
  avant_machine* rejected = nullptr;
  char* rejected_json = nullptr;
  const avant_status rejected_status = avant_engine_build_ahr_json(
      engine, rejected_document.data(), rejected_document.size(), &rejected,
      &rejected_json, &error);
  expect(rejected_status != AVANT_STATUS_OK,
         "C ABI rejects an unsupported machine");
  expect(rejected == nullptr, "C ABI does not return a rejected machine");
  expect(rejected_json != nullptr,
         "C ABI still returns a rejection report");
  if (rejected_json != nullptr) {
    expect(std::string(rejected_json).find("\"accepted\": false") !=
               std::string::npos,
           "C ABI rejection report is explicit");
    avant_string_free(rejected_json);
  }
  expect(error.status != AVANT_STATUS_OK &&
             std::string(error.message).find("Physical GPU") !=
                 std::string::npos,
         "C ABI rejection maps a descriptive error");

  if (machine != nullptr) {
    avant_machine_destroy(machine);
  }
  avant_engine_destroy(engine);

  char* stale_json = nullptr;
  expect(avant_engine_capabilities_json(engine, &stale_json, &error) ==
             AVANT_STATUS_INVALID_ARGUMENT,
         "C ABI rejects a destroyed engine handle without dereferencing it");
  expect(stale_json == nullptr,
         "C ABI leaves no JSON for a destroyed engine handle");
  expect(avant_machine_report_json(machine, &stale_json, &error) ==
             AVANT_STATUS_INVALID_ARGUMENT,
         "C ABI rejects a destroyed machine handle without dereferencing it");
  expect(stale_json == nullptr,
         "C ABI leaves no JSON for a destroyed machine handle");

  avant_error null_error{};
  null_error.struct_size = sizeof(null_error);
  null_error.abi_version = AVANT_CAPI_ABI_VERSION;
  avant_machine* unused = nullptr;
  expect(avant_engine_build_ahr_json(nullptr, document.data(),
                                     document.size(), &unused, nullptr,
                                     &null_error) ==
             AVANT_STATUS_INVALID_ARGUMENT,
         "C ABI rejects a NULL engine");
  expect(std::string(null_error.message).find("engine handle") !=
             std::string::npos,
         "C ABI reports the NULL-engine error message");
}
#endif

}  // namespace

int main() {
  test_status_and_time();
  test_json();
  test_cgroup_parsing();
  test_cpu_and_capabilities();
  test_physical_gpu_discovery();
  test_fabric();
  test_artificial_hardware();
  test_artificial_devices();
  test_compute_engine();
  test_construction_engine();
  test_evolution_engine();
  test_profiles_and_builder();
  test_memory_engine();
  test_reservations();
  test_runtime();
  test_plan();
  test_requests();
  test_ahr_engine();
#ifdef AVANT_HAS_CAPI
  test_capi();
#endif

  if (failures != 0) {
    std::cerr << failures << " test(s) failed\n";
    return 1;
  }
  std::cout << "all AvanT foundation tests passed\n";
  return 0;
}
