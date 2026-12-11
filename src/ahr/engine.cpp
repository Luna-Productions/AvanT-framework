// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avant/ahr/machine.hpp"
#include "avant/compute/operations.hpp"
#include "avant/construction/backend.hpp"
#include "avant/construction/construction.hpp"
#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/version.hpp"

namespace avant::ahr {
namespace {

bool is_power_of_two(std::size_t value) {
  return value != 0 && (value & (value - 1)) == 0;
}

bool is_supported_domain(std::string_view domain) {
  return domain == "host_ram" || domain == "tensor_memory" ||
         domain == "shared_memory" || domain == "unified_memory";
}

bool parse_unit_kind(std::string_view name, ProcessingUnitKind* kind) {
  if (name == "general") {
    *kind = ProcessingUnitKind::general;
  } else if (name == "matrix") {
    *kind = ProcessingUnitKind::matrix;
  } else if (name == "tensor") {
    *kind = ProcessingUnitKind::tensor;
  } else if (name == "vector") {
    *kind = ProcessingUnitKind::vector;
  } else if (name == "parallel") {
    *kind = ProcessingUnitKind::parallel;
  } else if (name == "reduction") {
    *kind = ProcessingUnitKind::reduction;
  } else if (name == "transform") {
    *kind = ProcessingUnitKind::transform;
  } else if (name == "specialized") {
    *kind = ProcessingUnitKind::specialized;
  } else {
    return false;
  }
  return true;
}

bool checked_add(std::uint64_t* total, std::uint64_t value) {
  if (value > std::numeric_limits<std::uint64_t>::max() - *total) {
    return false;
  }
  *total += value;
  return true;
}

bool checked_mul(std::uint64_t left, std::uint64_t right,
                 std::uint64_t* result) {
  if (left != 0 && right > std::numeric_limits<std::uint64_t>::max() / left) {
    return false;
  }
  *result = left * right;
  return true;
}

bool checked_mul_add(std::uint64_t* total, std::uint64_t left,
                     std::uint64_t right) {
  std::uint64_t product = 0;
  return checked_mul(left, right, &product) && checked_add(total, product);
}

std::string vram_space_id(const MachineSpec& spec) {
  return spec.gpu.id + ":vram";
}

std::vector<std::uint64_t> proportional_budget(
    std::uint64_t budget, const std::vector<std::uint64_t>& weights) {
  std::vector<std::uint64_t> out(weights.size(), 0);
  long double total_weight = 0.0L;
  for (const std::uint64_t weight : weights) {
    total_weight += static_cast<long double>(weight);
  }
  if (total_weight <= 0.0L || budget == 0) {
    return out;
  }
  struct Fraction {
    long double value;
    std::size_t index;
  };
  std::vector<Fraction> fractions;
  std::uint64_t assigned = 0;
  for (std::size_t index = 0; index < weights.size(); ++index) {
    const long double exact =
        static_cast<long double>(weights[index]) * budget / total_weight;
    std::uint64_t share = static_cast<std::uint64_t>(std::floor(exact));
    if (share == 0 && weights[index] > 0) {
      share = 1;
    }
    out[index] = share;
    assigned += share;
    fractions.push_back({exact - std::floor(exact), index});
  }
  while (assigned > budget) {
    std::size_t largest = weights.size();
    for (std::size_t index = 0; index < out.size(); ++index) {
      if (out[index] > 1 &&
          (largest == weights.size() || out[index] > out[largest])) {
        largest = index;
      }
    }
    if (largest == weights.size()) {
      break;
    }
    --out[largest];
    --assigned;
  }
  std::sort(fractions.begin(), fractions.end(),
            [](const Fraction& left, const Fraction& right) {
              return left.value > right.value;
            });
  std::size_t cursor = 0;
  while (assigned < budget && !fractions.empty()) {
    ++out[fractions[cursor % fractions.size()].index];
    ++assigned;
    ++cursor;
  }
  return out;
}

std::vector<unsigned> proportional_threads(unsigned budget,
                                           const std::vector<unsigned>& wants) {
  std::vector<std::uint64_t> weights;
  weights.reserve(wants.size());
  for (const unsigned want : wants) {
    weights.push_back(want);
  }
  const auto shares = proportional_budget(budget, weights);
  std::vector<unsigned> out;
  out.reserve(shares.size());
  for (const std::uint64_t share : shares) {
    out.push_back(static_cast<unsigned>(share));
  }
  return out;
}

struct BackingPlan {
  std::vector<unsigned> cpu_threads;
  unsigned gpu_threads = 0;
  std::vector<std::uint64_t> space_bytes;
  std::uint64_t vram_bytes = 0;
};

struct Analysis {
  std::vector<ValidationIssue> errors;
  std::vector<ValidationIssue> warnings;
  std::vector<std::string> limitations;
  CapacityReport capacity;
  BackingPlan plan;
  bool gpu_requested = false;
};

void add_error(Analysis& analysis, std::string code, std::string field,
               std::string message) {
  analysis.errors.push_back(
      {std::move(code), std::move(field), std::move(message)});
}

void add_warning(Analysis& analysis, std::string code, std::string field,
                 std::string message) {
  analysis.warnings.push_back(
      {std::move(code), std::move(field), std::move(message)});
}

std::string resolved_backend(const MachineSpec& spec) {
  if (spec.backend == "auto") {
    return "cpu-kernel";
  }
  if (spec.backend == "cpu") {
    return "cpu-matmul";
  }
  return spec.backend;
}

Analysis analyze(const MachineSpec& spec, const CpuInfo& cpu) {
  Analysis analysis;
  analysis.capacity.schema = std::string(kAhrCapacitySchema);
  analysis.capacity.host.logical_cores = cpu.logical_cores;
  analysis.capacity.host.affinity_cores = cpu.affinity_cores;
  analysis.capacity.host.effective_cores = cpu.effective_cores;
  analysis.capacity.host.memory_total_bytes =
      cpu.host_memory.effective_total_bytes;
  analysis.capacity.host.memory_available_bytes =
      cpu.host_memory.effective_available_bytes;
  analysis.capacity.overcommit_enabled =
      spec.overcommit.mode == OvercommitMode::allow;
  analysis.capacity.overcommit_ratio = spec.overcommit.max_ratio;
  analysis.capacity.overcommit_policy =
      overcommit_mode_name(spec.overcommit.mode);
  analysis.capacity.execution.backend = resolved_backend(spec);
  analysis.capacity.execution.execution_class = "cpu";
  analysis.capacity.execution.available =
      analysis.capacity.execution.backend == "cpu-kernel" ||
      analysis.capacity.execution.backend == "cpu-matmul";

  analysis.gpu_requested = spec.gpu.enabled || spec.kind == "software_gpu" ||
                           spec.kind == "gpu";

  if (spec.kind == "gpu") {
    add_error(analysis, "gpu.physical_unsupported", "kind",
              "Physical GPU construction is not implemented. Use a software "
              "GPU (gpu.backend='software') for CPU-backed emulation.");
  }
  if (spec.kind != "cpu" && spec.kind != "software_gpu" &&
      spec.kind != "gpu" && spec.kind != "heterogeneous") {
    add_error(analysis, "kind.unknown", "kind",
              "Unknown AHNR machine kind '" + spec.kind + "'.");
  }
  if (!analysis.capacity.execution.available) {
    add_error(analysis, "backend.unavailable", "backend",
              "Execution backend '" + spec.backend +
                  "' is not implemented in this build.");
  }
  if (spec.scheduling_policy != "fifo") {
    add_error(analysis, "scheduling.unsupported", "scheduling.policy",
              "Scheduling policy '" + spec.scheduling_policy +
                  "' is not implemented; FIFO is the only supported policy.");
  }
  if (spec.isolation != "process-local") {
    add_error(analysis, "isolation.unsupported", "scheduling.isolation",
              "Isolation '" + spec.isolation +
                  "' is not implemented; process-local is the only supported "
                  "mode.");
  }
  if (spec.overcommit.mode == OvercommitMode::allow &&
      (!std::isfinite(spec.overcommit.max_ratio) ||
       spec.overcommit.max_ratio < 1.0)) {
    add_error(analysis, "overcommit.invalid", "overcommit.max_ratio",
              "Overcommit max_ratio must be a finite number >= 1.0.");
  }

  std::set<std::string> unit_ids;
  std::vector<unsigned> requested_threads;
  std::uint64_t requested_units = 0;
  std::uint64_t logical_units_total = 0;
  for (std::size_t index = 0; index < spec.cpu_units.size(); ++index) {
    const CpuUnitSpec& unit = spec.cpu_units[index];
    const std::string field = "cpu.units[" + std::to_string(index) + "]";
    if (!unit_ids.insert(unit.id).second) {
      add_error(analysis, "unit.duplicate", field + ".id",
                "Duplicate processing-unit id '" + unit.id + "'.");
    }
    if (unit.logical_units == 0) {
      add_error(analysis, "unit.logical_units", field + ".logical_units",
                "A CPU unit group must contain at least one logical unit.");
    }
    if (unit.vcpus == 0) {
      add_error(analysis, "unit.vcpus", field + ".vcpus",
                "A CPU unit must declare at least one vCPU per logical unit.");
    }
    if (unit.threads == 0) {
      add_error(analysis, "unit.threads", field + ".threads",
                "A CPU unit group must declare at least one worker thread.");
    }
    ProcessingUnitKind kind = ProcessingUnitKind::matrix;
    if (!parse_unit_kind(unit.kind, &kind)) {
      add_error(analysis, "unit.kind", field + ".kind",
                "Unknown processing-unit kind '" + unit.kind + "'.");
    }
    if (unit.operations.empty()) {
      add_error(analysis, "unit.operations", field + ".operations",
                "A CPU unit must declare at least one operation.");
    }
    if (unit.dtypes.empty()) {
      add_error(analysis, "unit.dtypes", field + ".dtypes",
                "A CPU unit must declare at least one dtype.");
    }
    if (!checked_add(&logical_units_total, unit.logical_units)) {
      add_error(analysis, "capacity.overflow", field + ".logical_units",
                "Logical unit count overflows the supported range.");
    }
    if (!checked_mul_add(&requested_units, unit.vcpus, unit.logical_units)) {
      add_error(analysis, "capacity.overflow", field + ".vcpus",
                "vCPU count overflows the supported range.");
    }
    requested_threads.push_back(unit.threads);
  }
  if (spec.cpu_units.empty()) {
    add_error(analysis, "cpu.empty", "cpu.units",
              "An AHNR machine must declare at least one CPU unit.");
  }

  if (analysis.gpu_requested) {
    if (spec.gpu.logical_units == 0) {
      add_error(analysis, "gpu.logical_units", "gpu.logical_units",
                "A GPU group must contain at least one logical GPU.");
    }
    if (spec.gpu.backend != "software") {
      add_error(analysis, "gpu.backend_unsupported", "gpu.backend",
                "GPU backend '" + spec.gpu.backend +
                    "' is not implemented. Only 'software' GPU emulation is "
                    "available; physical GPU construction is rejected.");
    }
    if (spec.gpu.compute_units == 0) {
      add_error(analysis, "gpu.compute_units", "gpu.compute_units",
                "A software GPU must declare at least one compute unit.");
    }
    if (spec.gpu.threads == 0) {
      add_error(analysis, "gpu.threads", "gpu.threads",
                "A software GPU must declare at least one worker thread.");
    }
    if (spec.gpu.operations.empty()) {
      add_error(analysis, "gpu.operations", "gpu.operations",
                "A software GPU must declare at least one operation.");
    }
    if (spec.gpu.dtypes.empty()) {
      add_error(analysis, "gpu.dtypes", "gpu.dtypes",
                "A software GPU must declare at least one dtype.");
    }
    if (!unit_ids.insert(spec.gpu.id).second) {
      add_error(analysis, "unit.duplicate", "gpu.id",
                "GPU id '" + spec.gpu.id +
                    "' collides with a processing-unit id.");
    }
    requested_threads.push_back(spec.gpu.threads);
    analysis.capacity.execution.software_emulation = true;
  } else if (spec.gpu.vram_bytes > 0) {
    add_error(analysis, "gpu.vram_without_gpu", "gpu.vram_bytes",
              "gpu.vram_bytes requires gpu.enabled=true.");
  }

  std::set<std::string> space_ids;
  std::uint64_t configured_memory = 0;
  for (std::size_t index = 0; index < spec.memory_spaces.size(); ++index) {
    const MemorySpaceSpec& space = spec.memory_spaces[index];
    const std::string field = "memory.spaces[" + std::to_string(index) + "]";
    if (!space_ids.insert(space.id).second) {
      add_error(analysis, "memory.duplicate", field + ".id",
                "Duplicate memory-space id '" + space.id + "'.");
    }
    if (!is_supported_domain(space.domain)) {
      add_error(analysis, "memory.domain_unsupported", field + ".domain",
                "No allocator is implemented for memory domain '" +
                    space.domain +
                    "'. Only host-backed domains are executable.");
    }
    if (!space.local) {
      add_error(analysis, "memory.remote", field + ".local",
                "Remote memory spaces are not implemented.");
    }
    if (!is_power_of_two(space.alignment)) {
      add_error(analysis, "memory.alignment", field + ".alignment",
                "Memory-space alignment must be a power of two.");
    }
    if (!checked_add(&configured_memory, space.bytes)) {
      add_error(analysis, "capacity.overflow", field + ".bytes",
                "Configured memory overflows the supported range.");
    }
  }
  if (spec.memory_spaces.empty()) {
    add_error(analysis, "memory.empty", "memory.spaces",
              "An AHNR machine must declare at least one memory space.");
  }

  std::uint64_t configured_storage = 0;
  for (std::size_t index = 0; index < spec.storage.size(); ++index) {
    const StorageSpec& storage = spec.storage[index];
    const std::string field = "storage[" + std::to_string(index) + "]";
    if (!checked_add(&configured_storage, storage.bytes)) {
      add_error(analysis, "capacity.overflow", field + ".bytes",
                "Configured storage overflows the supported range.");
    }
    if (storage.required) {
      add_error(analysis, "storage.unsupported", field + ".required",
                "Storage backing is not implemented; a required storage "
                "device cannot be satisfied.");
    } else if (storage.backing != "none") {
      add_error(analysis, "storage.backing_unsupported", field + ".backing",
                "Storage backing '" + storage.backing +
                    "' is not implemented.");
    } else {
      add_warning(analysis, "storage.declarative", field,
                  "Storage entry is declarative metadata only; it has no "
                  "allocator or backing capacity.");
    }
  }

  std::uint64_t configured_vram = 0;
  if (analysis.gpu_requested) {
    if (!checked_mul(spec.gpu.vram_bytes, spec.gpu.logical_units,
                     &configured_vram)) {
      add_error(analysis, "capacity.overflow", "gpu.vram_bytes",
                "Configured VRAM overflows the supported range.");
      configured_vram = std::numeric_limits<std::uint64_t>::max();
    }
  }
  if (analysis.gpu_requested && configured_vram > 0) {
    if (space_ids.count(vram_space_id(spec)) != 0) {
      add_error(analysis, "gpu.vram_id_conflict", "gpu.id",
                "The software GPU VRAM space id '" + vram_space_id(spec) +
                    "' collides with a declared memory space.");
    }
  }

  // CPU backing: artificial vCPUs may exceed physical cores, but worker
  // threads never do.
  std::uint64_t requested_thread_total = 0;
  for (const unsigned threads : requested_threads) {
    if (!checked_add(&requested_thread_total, threads)) {
      add_error(analysis, "capacity.overflow", "cpu.units",
                "Requested worker threads overflow the supported range.");
    }
  }
  if (requested_thread_total > std::numeric_limits<unsigned>::max()) {
    add_error(analysis, "capacity.threads_overflow", "cpu.units",
              "Requested worker threads exceed the supported range.");
  }
  const double effective_cores = avant::effective_cpu_cores(cpu);
  const unsigned physical_thread_limit =
      effective_cores <= 0.0
          ? 0
          : static_cast<unsigned>(std::max(1.0, std::floor(effective_cores)));
  if (physical_thread_limit == 0) {
    add_error(analysis, "host.cpu_unknown", "cpu",
              "Measured effective CPU capacity is zero or unknown.");
  }
  if (requested_thread_total == 0) {
    add_error(analysis, "cpu.no_threads", "cpu.units",
              "The machine requests no worker threads.");
  }
  const unsigned backed_threads =
      static_cast<unsigned>(std::min<std::uint64_t>(
          requested_thread_total, physical_thread_limit));
  if (backed_threads > 0 && requested_threads.size() > backed_threads) {
    add_error(analysis, "cpu.thread_backing",
              "cpu.units",
              "Not enough backed worker threads for every processing unit.");
  } else if (!requested_threads.empty() && backed_threads > 0) {
    analysis.plan.cpu_threads =
        proportional_threads(backed_threads, requested_threads);
    if (analysis.gpu_requested) {
      analysis.plan.gpu_threads = analysis.plan.cpu_threads.back();
      analysis.plan.cpu_threads.pop_back();
    }
  }

  // Memory backing: configured capacity is clamped to measured availability
  // only under an explicit overcommit policy.
  std::uint64_t configured_total = 0;
  if (!checked_add(&configured_total, configured_memory) ||
      !checked_add(&configured_total, configured_vram)) {
    add_error(analysis, "capacity.overflow", "memory",
              "Configured memory and VRAM overflow the supported range.");
    configured_total = std::numeric_limits<std::uint64_t>::max();
  }
  const std::uint64_t available_memory =
      cpu.host_memory.available_known
          ? cpu.host_memory.effective_available_bytes
          : 0;
  if (available_memory == 0) {
    add_error(analysis, "host.memory_unknown", "memory",
              "Measured effective host memory is zero or unknown.");
  }
  std::vector<std::uint64_t> space_weights;
  space_weights.reserve(spec.memory_spaces.size() +
                        (configured_vram > 0 ? 1 : 0));
  for (const auto& space : spec.memory_spaces) {
    space_weights.push_back(space.bytes);
  }
  if (configured_vram > 0) {
    space_weights.push_back(configured_vram);
  }

  std::vector<std::uint64_t> backed_shares;
  if (configured_total > 0 && available_memory > 0) {
    if (configured_total <= available_memory) {
      backed_shares = space_weights;
    } else if (spec.overcommit.mode != OvercommitMode::allow) {
      add_error(analysis, "memory.overcommit_rejected", "memory",
                "Configured memory (" + std::to_string(configured_total) +
                    " bytes) exceeds measured effective availability (" +
                    std::to_string(available_memory) +
                    " bytes). Enable overcommit explicitly to allow an "
                    "unbacked artificial capacity.");
    } else {
      const long double limit =
          static_cast<long double>(available_memory) *
          static_cast<long double>(spec.overcommit.max_ratio);
      if (static_cast<long double>(configured_total) > limit) {
        add_error(analysis, "memory.overcommit_limit", "overcommit.max_ratio",
                  "Configured memory (" + std::to_string(configured_total) +
                      " bytes) exceeds the overcommit limit of " +
                      std::to_string(static_cast<double>(limit)) + " bytes.");
      } else {
        std::size_t non_zero = 0;
        for (const auto weight : space_weights) {
          if (weight > 0) {
            ++non_zero;
          }
        }
        if (non_zero > available_memory) {
          add_error(analysis, "memory.overcommit_granularity", "memory",
                    "Backing capacity is too small to back every memory "
                    "space with at least one byte.");
        } else {
          backed_shares =
              proportional_budget(available_memory, space_weights);
        }
      }
    }
  }
  if (backed_shares.size() == space_weights.size()) {
    analysis.plan.space_bytes.assign(backed_shares.begin(),
                                     backed_shares.end());
    if (configured_vram > 0) {
      analysis.plan.vram_bytes = analysis.plan.space_bytes.back();
      analysis.plan.space_bytes.pop_back();
    }
  }

  std::uint64_t backed_memory = 0;
  for (const auto bytes : analysis.plan.space_bytes) {
    if (!checked_add(&backed_memory, bytes)) {
      add_error(analysis, "capacity.overflow", "memory",
                "Backed memory overflows the supported range.");
    }
  }
  const std::uint64_t backed_vram = analysis.plan.vram_bytes;

  std::uint64_t unit_memory = 0;
  for (const auto& unit : spec.cpu_units) {
    if (!checked_mul_add(&unit_memory, unit.memory_bytes,
                         unit.logical_units)) {
      add_error(analysis, "capacity.overflow", "cpu.units",
                "Processing-unit memory overflows the supported range.");
    }
  }
  if (unit_memory > backed_memory) {
    add_error(analysis, "memory.unit_requirement", "cpu.units",
              "Processing units declare " + std::to_string(unit_memory) +
                  " bytes, exceeding backed memory (" +
                  std::to_string(backed_memory) + " bytes).");
  }

  analysis.capacity.artificial.logical_units = logical_units_total;
  analysis.capacity.artificial.gpu_units =
      analysis.gpu_requested ? spec.gpu.logical_units : 0;
  analysis.capacity.artificial.vcpus = requested_units;
  analysis.capacity.artificial.requested_worker_threads =
      static_cast<unsigned>(std::min<std::uint64_t>(
          requested_thread_total, std::numeric_limits<unsigned>::max()));
  analysis.capacity.artificial.memory_bytes = configured_memory;
  analysis.capacity.artificial.vram_bytes = configured_vram;
  analysis.capacity.artificial.storage_bytes = configured_storage;
  analysis.capacity.backed.worker_threads = backed_threads;
  analysis.capacity.backed.memory_bytes = backed_memory;
  analysis.capacity.backed.vram_bytes = backed_vram;
  analysis.capacity.backed.allocated_memory_bytes = 0;
  analysis.capacity.backed.available_memory_bytes = backed_memory;
  analysis.capacity.unavailable.worker_threads = static_cast<unsigned>(
      std::min<std::uint64_t>(requested_thread_total - backed_threads,
                              std::numeric_limits<unsigned>::max()));
  analysis.capacity.unavailable.memory_bytes =
      configured_memory - backed_memory;
  analysis.capacity.unavailable.vram_bytes = configured_vram - backed_vram;
  analysis.capacity.unavailable.storage_bytes = configured_storage;

  // Explicit interconnects are validated against declared endpoints. When
  // none are declared, the engine generates a host-memcpy link from every unit
  // to every memory space.
  std::set<std::string> link_ids;
  for (std::size_t index = 0; index < spec.interconnects.size(); ++index) {
    const InterconnectSpec& link = spec.interconnects[index];
    const std::string field =
        "interconnects[" + std::to_string(index) + "]";
    if (!link_ids.insert(link.id).second) {
      add_error(analysis, "interconnect.duplicate", field + ".id",
                "Duplicate interconnect id '" + link.id + "'.");
    }
    const bool from_unit = unit_ids.count(link.from) != 0;
    const bool to_unit = unit_ids.count(link.to) != 0;
    const bool from_space = space_ids.count(link.from) != 0;
    const bool to_space = space_ids.count(link.to) != 0;
    const bool vram_endpoint =
        configured_vram > 0 &&
        (link.from == vram_space_id(spec) || link.to == vram_space_id(spec));
    if ((!from_unit && !from_space && !vram_endpoint) ||
        (!to_unit && !to_space && !vram_endpoint)) {
      add_error(analysis, "interconnect.endpoint", field,
                "Interconnect endpoint is not a declared processing unit or "
                "memory space.");
    }
    if (link.mechanism != "host_memcpy" && link.mechanism != "memcpy") {
      add_error(analysis, "interconnect.mechanism", field + ".mechanism",
                "Transfer mechanism '" + link.mechanism +
                    "' has no implementation.");
    }
    if (link.synchronization != "synchronous") {
      add_error(analysis, "interconnect.synchronization",
                field + ".synchronization",
                "Synchronization '" + link.synchronization +
                    "' is not implemented; host transfers are synchronous.");
    }
    if (!link.local) {
      add_error(analysis, "interconnect.remote", field + ".local",
                "Non-local interconnects are not implemented.");
    }
  }
  if (!spec.interconnects.empty()) {
    for (const auto& unit : unit_ids) {
      bool connected = false;
      for (const auto& link : spec.interconnects) {
        const bool unit_endpoint = link.from == unit || link.to == unit;
        const std::string other = link.from == unit ? link.to : link.from;
        const bool memory_endpoint =
            space_ids.count(other) != 0 ||
            (configured_vram > 0 && other == vram_space_id(spec));
        if (unit_endpoint && memory_endpoint) {
          connected = true;
          break;
        }
      }
      if (!connected) {
        add_error(analysis, "interconnect.unit_unconnected", "interconnects",
                  "Processing unit '" + unit +
                      "' has no interconnect to a memory space.");
      }
    }
  }

  std::set<std::string> queue_ids;
  for (std::size_t index = 0; index < spec.queues.size(); ++index) {
    const QueueSpec& queue = spec.queues[index];
    const std::string field = "queues[" + std::to_string(index) + "]";
    if (!queue_ids.insert(queue.id).second) {
      add_error(analysis, "queue.duplicate", field + ".id",
                "Duplicate queue id '" + queue.id + "'.");
    }
    if (queue.depth == 0) {
      add_error(analysis, "queue.depth", field + ".depth",
                "Queue depth must be at least 1.");
    }
    if (queue.policy != "fifo") {
      add_error(analysis, "queue.policy", field + ".policy",
                "Queue policy '" + queue.policy +
                    "' is not implemented; FIFO is the only supported "
                    "policy.");
    }
  }

  analysis.limitations.push_back(
      "AHNR capacity is artificial. Execution remains bounded by the "
      "measured host and the selected backend.");
  if (analysis.gpu_requested) {
    analysis.limitations.push_back(
        "VRAM is host-backed software emulation. It is not physical device "
        "memory and it is not reported as GPU acceleration.");
  }
  if (configured_storage > 0) {
    analysis.limitations.push_back(
        "Storage entries are declarative metadata only; no storage backing is "
        "implemented.");
  }
  if (spec.overcommit.mode == OvercommitMode::allow) {
    analysis.limitations.push_back(
        "Overcommit is explicit. Configured capacity above backed capacity is "
        "reported as unavailable and is not silently allocated.");
  }
  if (analysis.capacity.unavailable.worker_threads > 0) {
    analysis.limitations.push_back(
        "The machine requests more worker threads than the host can back. The "
        "difference is reported as unavailable.");
  }
  if (logical_units_total > analysis.capacity.backed.worker_threads) {
    analysis.limitations.push_back(
        "Logical artificial units share the backed worker threads. Increasing "
        "logical_units increases represented quantity, not physical "
        "parallelism.");
  }
  return analysis;
}

ArchitectureSpec derive_architecture(const MachineSpec& spec,
                                     const Analysis& analysis) {
  ArchitectureSpec architecture;
  architecture.schema = std::string(kArchitectureSchema);
  architecture.id = spec.id;
  architecture.kind = analysis.gpu_requested ? "software_gpu" : "cpu";
  architecture.provenance = analysis.gpu_requested ? "software" : "physical";
  architecture.workload = spec.workload;
  architecture.backend_id = spec.backend;
  architecture.scheduling_policy = spec.scheduling_policy;
  architecture.isolation = spec.isolation;

  for (std::size_t index = 0; index < spec.cpu_units.size(); ++index) {
    const CpuUnitSpec& source = spec.cpu_units[index];
    ProcessingUnitSpec unit;
    unit.id = source.id;
    parse_unit_kind(source.kind, &unit.kind);
    unit.count = 1;
    unit.logical_units = source.logical_units;
    unit.threads =
        index < analysis.plan.cpu_threads.size()
            ? std::max(1u, analysis.plan.cpu_threads[index])
            : 1u;
    unit.operations = source.operations;
    unit.dtypes = source.dtypes;
    unit.input_types = {"tensor"};
    unit.output_types = {"tensor"};
    unit.execution = "auto";
    unit.parallelism = "data";
    std::uint64_t unit_memory = 0;
    if (!checked_mul(source.memory_bytes, source.logical_units, &unit_memory)) {
      unit_memory = std::numeric_limits<std::uint64_t>::max();
    }
    unit.memory_bytes = unit_memory;
    unit.provenance = "physical";
    unit.measurement = "unmeasured";
    architecture.processing_units.push_back(std::move(unit));
  }
  if (analysis.gpu_requested) {
    ProcessingUnitSpec unit;
    unit.id = spec.gpu.id;
    unit.kind = ProcessingUnitKind::tensor;
    unit.count = 1;
    unit.logical_units = spec.gpu.logical_units;
    unit.threads = std::max(1u, analysis.plan.gpu_threads);
    unit.operations = spec.gpu.operations;
    unit.dtypes = spec.gpu.dtypes;
    unit.input_types = {"tensor"};
    unit.output_types = {"tensor"};
    unit.execution = "auto";
    unit.parallelism = "data";
    unit.provenance = "software";
    unit.measurement = "unmeasured";
    architecture.processing_units.push_back(std::move(unit));
  }

  for (std::size_t index = 0; index < spec.memory_spaces.size(); ++index) {
    const MemorySpaceSpec& source = spec.memory_spaces[index];
    avant::MemorySpaceSpec space;
    space.id = source.id;
    space.domain = source.domain;
    space.backing = "host";
    space.bytes =
        index < analysis.plan.space_bytes.size()
            ? analysis.plan.space_bytes[index]
            : 0;
    space.alignment = source.alignment;
    space.local = true;
    space.owner = spec.id;
    space.provenance = source.provenance;
    space.measured = false;
    architecture.memory_spaces.push_back(std::move(space));
  }
  if (analysis.gpu_requested && analysis.plan.vram_bytes > 0) {
    avant::MemorySpaceSpec space;
    space.id = vram_space_id(spec);
    space.domain = "host_ram";
    space.backing = "host";
    space.bytes = analysis.plan.vram_bytes;
    space.alignment = 64;
    space.local = true;
    space.owner = spec.id;
    space.provenance = "software";
    space.measured = false;
    architecture.memory_spaces.push_back(std::move(space));
  }

  if (spec.interconnects.empty()) {
    for (const auto& unit : architecture.processing_units) {
      for (const auto& space : architecture.memory_spaces) {
        avant::InterconnectSpec link;
        link.id = "link:" + unit.id + "->" + space.id;
        link.from = unit.id;
        link.to = space.id;
        architecture.interconnects.push_back(std::move(link));
      }
    }
  } else {
    for (const auto& source : spec.interconnects) {
      avant::InterconnectSpec link;
      link.id = source.id;
      link.from = source.from;
      link.to = source.to;
      link.mechanism = source.mechanism;
      link.synchronization = source.synchronization;
      link.local = source.local;
      architecture.interconnects.push_back(std::move(link));
    }
  }

  if (spec.queues.empty()) {
    ExecutionQueueSpec queue;
    queue.id = "queue:0";
    queue.depth = 1;
    queue.policy = "fifo";
    architecture.queues.push_back(std::move(queue));
  } else {
    for (const auto& source : spec.queues) {
      ExecutionQueueSpec queue;
      queue.id = source.id;
      queue.depth = source.depth;
      queue.policy = source.policy;
      architecture.queues.push_back(std::move(queue));
    }
  }
  return architecture;
}

MachineBuildResult evaluate(const MachineSpec& spec, const CpuInfo& cpu) {
  MachineBuildResult result;
  result.schema = std::string(kAhrBuildSchema);
  result.generated_at = utc_now_iso8601();
  result.spec = spec;

  Analysis analysis = analyze(spec, cpu);
  result.validation.schema = std::string(kAhrValidationSchema);
  result.validation.generated_at = result.generated_at;
  result.validation.machine_id = spec.id;
  result.validation.errors = analysis.errors;
  result.validation.warnings = analysis.warnings;
  result.validation.capacity = analysis.capacity;
  result.validation.limitations = analysis.limitations;
  result.limitations = analysis.limitations;

  if (analysis.errors.empty()) {
    ArchitectureSpec architecture = derive_architecture(spec, analysis);
    auto compiled = compile_architecture(architecture, cpu);
    if (!compiled.ok()) {
      result.validation.errors.push_back(
          {"compile.failed", "architecture",
           compiled.status().to_string()});
    } else {
      result.device = compiled.value();
      if (!result.device.executable) {
        for (const auto& reason : result.device.reasons) {
          result.validation.errors.push_back(
              {"compile.rejected", "architecture", reason});
        }
      }
      for (const auto& limitation : result.device.limitations) {
        result.limitations.push_back(limitation);
      }
    }
  }

  result.validation.valid = result.validation.errors.empty();
  result.accepted = result.validation.valid && result.device.executable;
  return result;
}

void write_issue_array(std::ostringstream& out,
                       const std::vector<ValidationIssue>& issues) {
  out << "[";
  if (!issues.empty()) {
    out << "\n";
  }
  for (std::size_t index = 0; index < issues.size(); ++index) {
    out << "      {\n";
    out << "        \"code\": " << json::quote(issues[index].code) << ",\n";
    out << "        \"field\": " << json::quote(issues[index].field) << ",\n";
    out << "        \"message\": " << json::quote(issues[index].message)
        << "\n";
    out << "      }" << (index + 1 == issues.size() ? "\n" : ",\n");
  }
  out << "    ]";
}

void write_capacity(std::ostringstream& out, const CapacityReport& capacity) {
  out << "{\n";
  out << "    \"schema\": " << json::quote(capacity.schema) << ",\n";
  out << "    \"host\": {\n";
  out << "      \"logical_cores\": " << capacity.host.logical_cores << ",\n";
  out << "      \"affinity_cores\": " << capacity.host.affinity_cores << ",\n";
  out << "      \"effective_cores\": " << capacity.host.effective_cores
      << ",\n";
  out << "      \"memory_total_bytes\": " << capacity.host.memory_total_bytes
      << ",\n";
  out << "      \"memory_available_bytes\": "
      << capacity.host.memory_available_bytes << "\n";
  out << "    },\n";
  out << "    \"artificial\": {\n";
  out << "      \"logical_units\": " << capacity.artificial.logical_units
      << ",\n";
  out << "      \"gpu_units\": " << capacity.artificial.gpu_units << ",\n";
  out << "      \"vcpus\": " << capacity.artificial.vcpus << ",\n";
  out << "      \"requested_worker_threads\": "
      << capacity.artificial.requested_worker_threads << ",\n";
  out << "      \"memory_bytes\": " << capacity.artificial.memory_bytes
      << ",\n";
  out << "      \"vram_bytes\": " << capacity.artificial.vram_bytes << ",\n";
  out << "      \"storage_bytes\": " << capacity.artificial.storage_bytes
      << "\n";
  out << "    },\n";
  out << "    \"backed\": {\n";
  out << "      \"worker_threads\": " << capacity.backed.worker_threads
      << ",\n";
  out << "      \"memory_bytes\": " << capacity.backed.memory_bytes << ",\n";
  out << "      \"vram_bytes\": " << capacity.backed.vram_bytes << ",\n";
  out << "      \"allocated_memory_bytes\": "
      << capacity.backed.allocated_memory_bytes << ",\n";
  out << "      \"available_memory_bytes\": "
      << capacity.backed.available_memory_bytes << "\n";
  out << "    },\n";
  out << "    \"unavailable\": {\n";
  out << "      \"worker_threads\": " << capacity.unavailable.worker_threads
      << ",\n";
  out << "      \"memory_bytes\": " << capacity.unavailable.memory_bytes
      << ",\n";
  out << "      \"vram_bytes\": " << capacity.unavailable.vram_bytes << ",\n";
  out << "      \"storage_bytes\": " << capacity.unavailable.storage_bytes
      << "\n";
  out << "    },\n";
  out << "    \"execution\": {\n";
  out << "      \"backend\": " << json::quote(capacity.execution.backend)
      << ",\n";
  out << "      \"execution_class\": "
      << json::quote(capacity.execution.execution_class) << ",\n";
  out << "      \"available\": "
      << (capacity.execution.available ? "true" : "false") << ",\n";
  out << "      \"software_emulation\": "
      << (capacity.execution.software_emulation ? "true" : "false") << "\n";
  out << "    },\n";
  out << "    \"overcommit\": {\n";
  out << "      \"enabled\": "
      << (capacity.overcommit_enabled ? "true" : "false") << ",\n";
  out << "      \"mode\": " << json::quote(capacity.overcommit_policy) << ",\n";
  out << "      \"max_ratio\": ";
  if (std::isfinite(capacity.overcommit_ratio)) {
    out << capacity.overcommit_ratio;
  } else {
    out << "null";
  }
  out << "\n";
  out << "    }\n";
  out << "  }";
}

}  // namespace

Result<ValidationReport> validate_machine_spec(const MachineSpec& spec) {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }
  return validate_machine_spec(spec, cpu.value());
}

Result<ValidationReport> validate_machine_spec(const MachineSpec& spec,
                                                const CpuInfo& cpu) {
  MachineBuildResult result = evaluate(spec, cpu);
  return result.validation;
}

Result<MachineBuildResult> build_machine(const MachineSpec& spec) {
  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }
  return evaluate(spec, cpu.value());
}

Result<DeviceExecutionRequest> parse_execution_request(std::string_view text) {
  auto parsed = json::parse(text);
  if (!parsed.ok()) {
    return parsed.status();
  }
  if (!parsed.value().is_object()) {
    return Status(StatusCode::invalid_argument,
                  "execution request must be a JSON object");
  }
  const json::Value& root = parsed.value();
  DeviceExecutionRequest request;

  if (const json::Value* operation = root.find("operation");
      operation != nullptr) {
    if (!operation->is_string() || operation->string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "field 'operation' must be a non-empty string");
    }
    request.operation = operation->string;
  }
  if (const json::Value* dtype = root.find("dtype"); dtype != nullptr) {
    if (!dtype->is_string() || dtype->string.empty()) {
      return Status(StatusCode::invalid_argument,
                    "field 'dtype' must be a non-empty string");
    }
    request.dtype = dtype->string;
  }
  const auto read_unsigned = [&root](std::string_view name,
                                     unsigned* target) -> Status {
    const json::Value* value = root.find(name);
    if (value == nullptr) {
      return Status::Ok();
    }
    if (!value->is_number() || value->number < 0.0 ||
        std::floor(value->number) != value->number ||
        value->number > std::numeric_limits<unsigned>::max()) {
      return Status(StatusCode::invalid_argument,
                    "field '" + std::string(name) +
                        "' must be a non-negative integer");
    }
    *target = static_cast<unsigned>(value->number);
    return Status::Ok();
  };
  const auto read_uint64 = [&root](std::string_view name,
                                   std::uint64_t* target) -> Status {
    const json::Value* value = root.find(name);
    if (value == nullptr) {
      return Status::Ok();
    }
    if (!value->is_number() || value->number < 0.0 ||
        std::floor(value->number) != value->number ||
        value->number >= 18446744073709551616.0) {
      return Status(StatusCode::invalid_argument,
                    "field '" + std::string(name) +
                        "' must be a non-negative integer");
    }
    *target = static_cast<std::uint64_t>(value->number);
    return Status::Ok();
  };
  Status status = read_unsigned("matrix_size", &request.matrix_size);
  if (!status.ok()) {
    return status;
  }
  status = read_unsigned("threads", &request.threads);
  if (!status.ok()) {
    return status;
  }
  status = read_uint64("timeout_ms", &request.timeout_ms);
  if (!status.ok()) {
    return status;
  }
  if (const json::Value* queue = root.find("queue_id"); queue != nullptr) {
    if (!queue->is_string()) {
      return Status(StatusCode::invalid_argument,
                    "field 'queue_id' must be a string");
    }
    request.queue_id = queue->string;
  }
  return request;
}

Result<ExecutionReport> execute_machine(
    const MachineBuildResult& machine, const DeviceExecutionRequest& request) {
  if (!machine.accepted) {
    std::string reason = "AHNR machine '" + machine.spec.id +
                         "' was rejected during validation";
    if (!machine.validation.errors.empty()) {
      reason += ": " + machine.validation.errors.front().message;
    }
    return Status(StatusCode::unsupported, reason);
  }
  return execute_device(machine.device, request);
}

std::string to_json(const CapacityReport& capacity) {
  std::ostringstream out;
  write_capacity(out, capacity);
  out << "\n";
  return out.str();
}

std::string to_json(const ValidationReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(report.generated_at) << ",\n";
  out << "  \"machine_id\": " << json::quote(report.machine_id) << ",\n";
  out << "  \"valid\": " << (report.valid ? "true" : "false") << ",\n";
  out << "  \"errors\": ";
  write_issue_array(out, report.errors);
  out << ",\n";
  out << "  \"warnings\": ";
  write_issue_array(out, report.warnings);
  out << ",\n";
  out << "  \"capacity\": ";
  write_capacity(out, report.capacity);
  out << ",\n";
  out << "  \"limitations\": " << json::array(report.limitations) << "\n";
  out << "}\n";
  return out.str();
}

std::string to_json(const MachineBuildResult& result) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(result.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(result.generated_at) << ",\n";
  out << "  \"accepted\": " << (result.accepted ? "true" : "false") << ",\n";
  out << "  \"validation\": ";
  const std::string validation = to_json(result.validation);
  std::string indented;
  std::size_t start = 0;
  while (start < validation.size()) {
    const std::size_t end = validation.find('\n', start);
    indented += "  ";
    indented += validation.substr(start, end - start);
    if (end == std::string::npos) {
      break;
    }
    indented += "\n";
    start = end + 1;
  }
  out << indented;
  out << ",\n";
  if (result.accepted) {
    out << "  \"machine\": {\n";
    out << "    \"schema\": \"avant.ahr-machine/v1\",\n";
    out << "    \"id\": " << json::quote(result.spec.id) << ",\n";
    out << "    \"capacity\": ";
    write_capacity(out, result.validation.capacity);
    out << ",\n";
    out << "    \"spec\": ";
    const std::string spec = to_json(result.spec);
    std::string indented_spec;
    start = 0;
    while (start < spec.size()) {
      const std::size_t end = spec.find('\n', start);
      indented_spec += "    ";
      indented_spec += spec.substr(start, end - start);
      if (end == std::string::npos) {
        break;
      }
      indented_spec += "\n";
      start = end + 1;
    }
    out << indented_spec << ",\n";
    out << "    \"compiled\": ";
    const std::string compiled = to_json(result.device);
    std::string indented_compiled;
    start = 0;
    while (start < compiled.size()) {
      const std::size_t end = compiled.find('\n', start);
      indented_compiled += "    ";
      indented_compiled += compiled.substr(start, end - start);
      if (end == std::string::npos) {
        break;
      }
      indented_compiled += "\n";
      start = end + 1;
    }
    out << indented_compiled << "\n";
    out << "  },\n";
  } else {
    out << "  \"machine\": null,\n";
  }
  out << "  \"limitations\": " << json::array(result.limitations) << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant::ahr
