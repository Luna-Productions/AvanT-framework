// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include "avant/evolution/evolution.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avant/core/json.hpp"
#include "avant/core/time.hpp"
#include "avant/hardware/cpu.hpp"
#include "avant/compute/operations.hpp"
#include "avant/scheduler/registry.hpp"
#include "avant/version.hpp"

namespace avant {
namespace {

constexpr std::uint64_t kMiB = 1024ULL * 1024ULL;

std::uint64_t estimate_working_set(unsigned matrix_size) {
  const std::uint64_t n = matrix_size;
  if (n == 0) {
    return 0;
  }
  if (n > std::numeric_limits<std::uint64_t>::max() / n) {
    return std::numeric_limits<std::uint64_t>::max();
  }
  const std::uint64_t square = n * n;
  constexpr std::uint64_t kBytesPerElement = 8;
  constexpr std::uint64_t kMatrices = 3;
  if (square > std::numeric_limits<std::uint64_t>::max() /
                   (kBytesPerElement * kMatrices)) {
    return std::numeric_limits<std::uint64_t>::max();
  }
  return square * kBytesPerElement * kMatrices;
}

std::uint64_t candidate_memory_bytes(std::uint64_t working_set) {
  const std::uint64_t floor = 8 * kMiB;
  if (working_set > std::numeric_limits<std::uint64_t>::max() - kMiB) {
    return std::numeric_limits<std::uint64_t>::max();
  }
  return std::max(floor, working_set + kMiB);
}

ArchitectureSpec base_spec(std::string id, std::string kind,
                           std::string provenance,
                           std::string workload) {
  ArchitectureSpec spec;
  spec.schema = std::string(kArchitectureSchema);
  spec.id = std::move(id);
  spec.kind = std::move(kind);
  spec.provenance = std::move(provenance);
  spec.workload = std::move(workload);
  spec.backend_id = "cpu-matmul";
  spec.scheduling_policy = "fifo";
  spec.isolation = "process-local";
  return spec;
}

ProcessingUnitKind unit_kind_for_operation(std::string_view operation) {
  if (operation == "matmul") {
    return ProcessingUnitKind::matrix;
  }
  if (operation == "add" || operation == "subtract" ||
      operation == "multiply" || operation == "divide" ||
      operation == "relu" || operation == "sigmoid" ||
      operation == "tanh" || operation == "gelu" ||
      operation == "scale" || operation == "vector_add" ||
      operation == "vector_scale") {
    return ProcessingUnitKind::vector;
  }
  if (operation == "reduce_sum" || operation == "reduce_mean" ||
      operation == "reduce_max") {
    return ProcessingUnitKind::reduction;
  }
  if (operation == "transpose" || operation == "reshape") {
    return ProcessingUnitKind::transform;
  }
  if (operation == "attention" || operation == "layer_norm" ||
      operation == "softmax") {
    return ProcessingUnitKind::tensor;
  }
  return ProcessingUnitKind::general;
}

std::string candidate_backend(const WorkloadAnalysis& analysis) {
  if (analysis.operation == "matmul" && analysis.dtype == "uint64") {
    return "cpu-matmul";
  }
  return "cpu-kernel";
}

void add_unit(ArchitectureSpec& spec, std::string id, ProcessingUnitKind kind,
              unsigned count, unsigned threads, const WorkloadAnalysis& analysis) {
  ProcessingUnitSpec unit;
  unit.id = std::move(id);
  unit.kind = kind;
  unit.count = count;
  unit.threads = threads;
  unit.operations = {analysis.operation};
  unit.dtypes = {analysis.dtype};
  unit.execution = "auto";
  spec.processing_units.push_back(std::move(unit));
}

void add_memory(ArchitectureSpec& spec, std::string id, std::uint64_t bytes,
                std::string owner) {
  MemorySpaceSpec memory;
  memory.id = std::move(id);
  memory.domain = "host_ram";
  memory.bytes = bytes;
  memory.alignment = 64;
  memory.local = true;
  memory.owner = std::move(owner);
  spec.memory_spaces.push_back(std::move(memory));
}

void add_link(ArchitectureSpec& spec, std::string id, std::string from,
              std::string to) {
  InterconnectSpec link;
  link.id = std::move(id);
  link.from = std::move(from);
  link.to = std::move(to);
  link.mechanism = "host_memcpy";
  link.synchronization = "synchronous";
  link.local = true;
  spec.interconnects.push_back(std::move(link));
}

void add_queue(ArchitectureSpec& spec, std::string id, unsigned depth) {
  ExecutionQueueSpec queue;
  queue.id = std::move(id);
  queue.depth = depth;
  queue.policy = "fifo";
  spec.queues.push_back(std::move(queue));
}

CandidateArchitecture single_unit_candidate(const WorkloadAnalysis& analysis,
                                            std::string id, std::string strategy,
                                            std::string rationale,
                                            std::string kind,
                                            std::string provenance,
                                            ProcessingUnitKind unit_kind,
                                            unsigned threads,
                                            unsigned queue_depth) {
  CandidateArchitecture candidate;
  candidate.id = std::move(id);
  candidate.strategy = std::move(strategy);
  candidate.rationale = std::move(rationale);
  candidate.spec = base_spec(candidate.id, std::move(kind),
                             std::move(provenance), analysis.workload_class);
  candidate.spec.backend_id = candidate_backend(analysis);
  add_unit(candidate.spec, "unit:0", unit_kind, 1, threads, analysis);
  add_memory(candidate.spec, "host:0",
             candidate_memory_bytes(analysis.working_set_bytes), candidate.id);
  add_link(candidate.spec, "link:0", "unit:0", "host:0");
  add_queue(candidate.spec, "queue:0", queue_depth);
  return candidate;
}

std::string number(double value) {
  if (!std::isfinite(value)) {
    return "0";
  }
  std::ostringstream out;
  out << std::setprecision(6) << value;
  return out.str();
}

void write_strings(std::ostringstream& out,
                   const std::vector<std::string>& values,
                   std::string_view indent) {
  out << "[\n";
  for (std::size_t index = 0; index < values.size(); ++index) {
    out << indent << "  " << json::quote(values[index])
        << (index + 1 == values.size() ? "\n" : ",\n");
  }
  out << indent << "]";
}

void write_candidate(std::ostringstream& out,
                     const CandidateMeasurement& candidate) {
  out << "    {\n";
  out << "      \"id\": " << json::quote(candidate.id) << ",\n";
  out << "      \"strategy\": " << json::quote(candidate.strategy) << ",\n";
  out << "      \"rationale\": " << json::quote(candidate.rationale) << ",\n";
  out << "      \"kind\": " << json::quote(candidate.kind) << ",\n";
  out << "      \"backend\": " << json::quote(candidate.backend) << ",\n";
  out << "      \"state\": " << json::quote(candidate.state) << ",\n";
  out << "      \"compiled\": " << (candidate.compiled ? "true" : "false")
      << ",\n";
  out << "      \"executable\": " << (candidate.executable ? "true" : "false")
      << ",\n";
  out << "      \"executed\": " << (candidate.executed ? "true" : "false")
      << ",\n";
  out << "      \"succeeded\": " << (candidate.succeeded ? "true" : "false")
      << ",\n";
  out << "      \"worker_threads\": " << candidate.worker_threads << ",\n";
  out << "      \"wall_time_us\": " << candidate.wall_time_us << ",\n";
  out << "      \"cpu_time_us\": " << candidate.cpu_time_us << ",\n";
  out << "      \"checksum\": " << candidate.checksum << ",\n";
  out << "      \"working_set_bytes\": " << candidate.working_set_bytes
      << ",\n";
  out << "      \"memory_peak_bytes\": " << candidate.memory_peak_bytes
      << ",\n";
  out << "      \"node_count\": " << candidate.node_count << ",\n";
  out << "      \"speedup_vs_reference\": "
      << number(candidate.speedup_vs_reference) << ",\n";
  out << "      \"reasons\": ";
  write_strings(out, candidate.reasons, "      ");
  out << ",\n";
  out << "      \"warnings\": ";
  write_strings(out, candidate.warnings, "      ");
  out << "\n";
  out << "    }";
}

void add_unique(std::vector<std::string>& values, std::string value) {
  if (std::find(values.begin(), values.end(), value) == values.end()) {
    values.push_back(std::move(value));
  }
}

}  // namespace

Result<WorkloadAnalysis> analyze_workload(const EvolutionRequest& request) {
  if (request.operation.empty()) {
    return Status(StatusCode::invalid_argument,
                  "evolution operation must not be empty");
  }
  if (request.dtype.empty()) {
    return Status(StatusCode::invalid_argument,
                  "evolution dtype must not be empty");
  }
  if (request.matrix_size < 2) {
    return Status(StatusCode::invalid_argument,
                  "evolution matrix size must be at least 2");
  }

  auto cpu = discover_cpu();
  if (!cpu.ok()) {
    return cpu.status();
  }

  WorkloadAnalysis analysis;
  analysis.workload_class =
      request.workload.empty() ? "general" : request.workload;
  analysis.operation = request.operation;
  analysis.dtype = request.dtype;
  analysis.matrix_size = request.matrix_size;
  analysis.effective_cores = cpu.value().effective_cores;
  analysis.effective_memory_bytes =
      cpu.value().host_memory.effective_available_bytes;
  analysis.working_set_bytes = estimate_working_set(request.matrix_size);

  const OperationDescriptor* operation = find_operation(request.operation);
  analysis.operation_registered = operation != nullptr;
  const bool dtype_supported =
      operation != nullptr &&
      compute::operation_supports_dtype(request.operation, request.dtype);
  const bool kernel_implemented =
      operation != nullptr && operation->status == "implemented" &&
      !operation->backend.empty();
  const std::string backend_id =
      operation != nullptr && !operation->backend.empty()
          ? operation->backend
          : "cpu-matmul";
  const auto backend = find_backend(backend_id);
  analysis.backend_available = backend.has_value() && backend->available;
  analysis.operation_executable =
      analysis.operation_registered && dtype_supported && kernel_implemented &&
      analysis.backend_available;

  const unsigned measured_threads = static_cast<unsigned>(
      std::max(1.0, std::floor(analysis.effective_cores)));
  if (request.target_threads == 0) {
    analysis.target_threads = std::min(measured_threads, 4U);
  } else {
    analysis.target_threads =
        std::min(request.target_threads, measured_threads);
  }
  if (analysis.target_threads == 0) {
    analysis.target_threads = 1;
  }
  analysis.parallel_opportunity =
      measured_threads >= 2 && request.matrix_size >= 32;

  analysis.observations.push_back(
      "Measured " + number(analysis.effective_cores) +
      " effective CPU core(s); the candidate generator uses " +
      std::to_string(analysis.target_threads) + " worker thread(s).");
  analysis.observations.push_back(
      "Estimated working set is " + std::to_string(analysis.working_set_bytes) +
      " bytes; effective available host memory is " +
      std::to_string(analysis.effective_memory_bytes) + " bytes.");
  if (analysis.operation_executable) {
    analysis.observations.push_back(
        "Operation '" + analysis.operation + "' with dtype '" +
        analysis.dtype + "' is executable through '" + backend_id + "'.");
  } else if (!analysis.operation_registered) {
    analysis.observations.push_back(
        "Operation '" + analysis.operation +
        "' is not registered; candidates will be reported as rejected.");
  } else if (!kernel_implemented) {
    analysis.observations.push_back(
        "Operation '" + analysis.operation + "' is " + operation->status +
        " and has no implemented kernel; candidates will be rejected.");
  } else if (!dtype_supported) {
    analysis.observations.push_back(
        "Operation '" + analysis.operation + "' does not support dtype '" +
        analysis.dtype + "'.");
  } else {
    analysis.observations.push_back(
        "Backend '" + backend_id +
        "' is unavailable; candidates will be reported as rejected.");
  }
  analysis.observations.push_back(
      "Workload class '" + analysis.workload_class +
      "' is intent metadata in this prototype; it does not yet select a "
      "different kernel or optimizer.");
  if (request.target_threads > measured_threads) {
    analysis.observations.push_back(
        "Requested " + std::to_string(request.target_threads) +
        " thread(s), reduced to measured effective capacity.");
  }
  if (!analysis.parallel_opportunity) {
    analysis.observations.push_back(
        "Measured parallelism or matrix size is too small for a strong "
        "parallel candidate; this is a hypothesis, not a measured result.");
  }
  return analysis;
}

std::vector<CandidateArchitecture> generate_candidates(
    const WorkloadAnalysis& analysis) {
  std::vector<CandidateArchitecture> candidates;
  const std::uint64_t memory_bytes =
      candidate_memory_bytes(analysis.working_set_bytes);

  candidates.push_back(single_unit_candidate(
      analysis, "reference-serial", "serial-reference",
      "Single matrix unit with one worker thread. This is the measured "
      "baseline, not a claim of optimality.",
      "cpu", "physical", unit_kind_for_operation(analysis.operation), 1, 1));

  if (analysis.target_threads > 1) {
    candidates.push_back(single_unit_candidate(
        analysis, "parallel-cpu", "parallel-reference",
        "Single matrix unit with multiple worker threads over the measured "
        "host CPU. It tests whether available parallelism helps this workload.",
        "cpu", "physical", unit_kind_for_operation(analysis.operation),
        analysis.target_threads, 4));
  }

  candidates.push_back(single_unit_candidate(
      analysis, "tensor-software-gpu", "software-tensor",
      "A software GPU composed from a tensor processing unit and FIFO dispatch "
      "queue. It executes on the CPU backend and is not physical GPU "
      "acceleration.",
      "software_gpu", "software", ProcessingUnitKind::tensor,
      analysis.target_threads, 4));

  if (analysis.target_threads > 1) {
    CandidateArchitecture wide;
    wide.id = "wide-tensor-software-gpu";
    wide.strategy = "wide-software-tensor";
    wide.rationale =
        "Two tensor units share a host-memory space and a dispatch queue. The "
        "current runtime still executes one request synchronously, so this "
        "candidate tests composition rather than concurrent multi-device "
        "execution.";
    wide.spec = base_spec(wide.id, "software_gpu", "software",
                          analysis.workload_class);
    wide.spec.backend_id = candidate_backend(analysis);
    add_unit(wide.spec, "tensor:0", ProcessingUnitKind::tensor, 1, 1,
             analysis);
    add_unit(wide.spec, "tensor:1", ProcessingUnitKind::tensor, 1, 1,
             analysis);
    add_memory(wide.spec, "host:0", memory_bytes, wide.id);
    add_link(wide.spec, "link:0", "tensor:0", "host:0");
    add_link(wide.spec, "link:1", "tensor:1", "host:0");
    add_queue(wide.spec, "queue:0", 8);
    candidates.push_back(std::move(wide));
  }

  if (analysis.workload_class == "memory-intensive" &&
      memory_bytes <= std::numeric_limits<std::uint64_t>::max() / 2) {
    CandidateArchitecture hierarchical;
    hierarchical.id = "hierarchical-host";
    hierarchical.strategy = "hierarchical-memory";
    hierarchical.rationale =
        "Two explicit host-memory spaces connected to one matrix unit. The "
        "current executor uses one staging space, so this is an architectural "
        "probe, not a claim of hierarchy performance.";
    hierarchical.spec = base_spec(hierarchical.id, "cpu", "physical",
                                  analysis.workload_class);
    hierarchical.spec.backend_id = candidate_backend(analysis);
    add_unit(hierarchical.spec, "unit:0",
             unit_kind_for_operation(analysis.operation), 1,
             analysis.target_threads, analysis);
    add_memory(hierarchical.spec, "host:0", memory_bytes, hierarchical.id);
    add_memory(hierarchical.spec, "host:1", memory_bytes, hierarchical.id);
    add_link(hierarchical.spec, "link:0", "unit:0", "host:0");
    add_link(hierarchical.spec, "link:1", "unit:0", "host:1");
    add_queue(hierarchical.spec, "queue:0", 2);
    candidates.push_back(std::move(hierarchical));
  }

  return candidates;
}

Result<EvolutionReport> evolve_architecture(const EvolutionRequest& request) {
  auto analysis = analyze_workload(request);
  if (!analysis.ok()) {
    return analysis.status();
  }

  EvolutionReport report;
  report.schema = std::string(kEvolutionSchema);
  report.generated_at = utc_now_iso8601();
  report.request = request;
  report.analysis = analysis.value();

  const auto candidates = generate_candidates(analysis.value());
  if (candidates.empty()) {
    return Status(StatusCode::internal,
                  "architecture evolution generated no candidates");
  }

  DeviceRegistry registry;
  for (const auto& candidate : candidates) {
    CandidateMeasurement measurement;
    measurement.id = candidate.id;
    measurement.strategy = candidate.strategy;
    measurement.rationale = candidate.rationale;

    auto compiled = compile_architecture(candidate.spec);
    if (!compiled.ok()) {
      measurement.reasons.push_back(compiled.status().to_string());
      report.candidates.push_back(std::move(measurement));
      continue;
    }

    measurement.compiled = true;
    measurement.kind = compiled.value().kind;
    measurement.backend = compiled.value().backend;
    measurement.state = device_state_name(compiled.value().state);
    measurement.executable = compiled.value().executable;
    measurement.worker_threads = compiled.value().worker_threads;
    measurement.reasons = compiled.value().reasons;
    measurement.warnings = compiled.value().warnings;
    if (!compiled.value().executable) {
      report.candidates.push_back(std::move(measurement));
      continue;
    }

    const std::string id = compiled.value().id;
    auto registered = registry.register_device(std::move(compiled.value()));
    if (!registered.ok()) {
      measurement.reasons.push_back(registered.to_string());
      report.candidates.push_back(std::move(measurement));
      continue;
    }

    DeviceExecutionRequest execution;
    execution.operation = request.operation;
    execution.dtype = request.dtype;
    execution.matrix_size = request.matrix_size;
    execution.timeout_ms = request.timeout_ms;
    auto result = execute_device(registry, id, execution);
    measurement.executed = true;
    if (!result.ok()) {
      measurement.state = "execution_rejected";
      measurement.reasons.push_back(result.status().to_string());
      report.candidates.push_back(std::move(measurement));
      continue;
    }

    measurement.state = execution_state_name(result.value().state);
    measurement.succeeded = result.value().succeeded;
    measurement.wall_time_us = result.value().wall_time_us;
    measurement.cpu_time_us = result.value().cpu_time_us;
    measurement.checksum = result.value().checksum;
    measurement.working_set_bytes = result.value().working_set_bytes;
    measurement.memory_peak_bytes = result.value().memory_peak_bytes;
    measurement.node_count = static_cast<unsigned>(std::min<std::uint64_t>(
        result.value().node_count, std::numeric_limits<unsigned>::max()));
    for (const auto& warning : result.value().warnings) {
      add_unique(measurement.warnings, warning);
    }
    if (!measurement.succeeded) {
      measurement.reasons.push_back(
          "Execution did not succeed: " + result.value().termination_reason);
    }
    report.candidates.push_back(std::move(measurement));
  }

  const CandidateMeasurement* reference = nullptr;
  for (const auto& candidate : report.candidates) {
    if (candidate.id == "reference-serial") {
      reference = &candidate;
      break;
    }
  }
  if (reference != nullptr) {
    report.reference_candidate = reference->id;
  }

  if (reference != nullptr && reference->succeeded) {
    for (auto& candidate : report.candidates) {
      if (candidate.succeeded && candidate.wall_time_us > 0) {
        candidate.speedup_vs_reference =
            static_cast<double>(reference->wall_time_us) /
            static_cast<double>(candidate.wall_time_us);
      }
    }
  }

  const CandidateMeasurement* best = nullptr;
  for (const auto& candidate : report.candidates) {
    if (!candidate.succeeded) {
      continue;
    }
    if (best == nullptr ||
        candidate.wall_time_us < best->wall_time_us ||
        (candidate.wall_time_us == best->wall_time_us &&
         candidate.worker_threads < best->worker_threads)) {
      best = &candidate;
    }
  }

  if (best == nullptr) {
    report.recommendation_reason =
        "No candidate produced a successful measured execution. The "
        "recommendation is empty; the bottlenecks explain why.";
  } else {
    report.recommended_candidate = best->id;
    report.recommendation_speedup =
        reference != nullptr && reference->succeeded && best->wall_time_us > 0
            ? static_cast<double>(reference->wall_time_us) /
                  static_cast<double>(best->wall_time_us)
            : 0.0;
    report.recommendation_reason =
        "Recommended '" + best->id +
        "' because it produced the lowest measured wall time (" +
        std::to_string(best->wall_time_us) +
        " us) among successful candidates. This is a recommendation only; "
        "the engine does not apply it.";
  }

  const auto add_bottleneck = [&report](std::string category,
                                        std::string detail,
                                        std::string evidence) {
    report.bottlenecks.push_back(
        {std::move(category), std::move(detail), std::move(evidence)});
  };
  if (!analysis.value().operation_executable) {
    add_bottleneck(
        "operation", "The requested operation has no executable kernel path.",
        "Operation '" + analysis.value().operation + "' with dtype '" +
            analysis.value().dtype + "' is not executable in this build.");
  }
  if (analysis.value().effective_cores < 2.0) {
    add_bottleneck(
        "parallelism",
        "Measured effective CPU capacity is too small for meaningful thread "
        "parallelism.",
        "Measured effective cores: " +
            number(analysis.value().effective_cores) + ".");
  }
  if (analysis.value().working_set_bytes >
      analysis.value().effective_memory_bytes) {
    add_bottleneck(
        "memory",
        "The estimated working set exceeds measured effective host memory.",
        "Working set " + std::to_string(analysis.value().working_set_bytes) +
            " bytes; effective available " +
            std::to_string(analysis.value().effective_memory_bytes) +
            " bytes.");
  }
  bool successful_software_gpu = false;
  bool all_success_cpu_backend = true;
  std::size_t successful_count = 0;
  for (const auto& candidate : report.candidates) {
    if (!candidate.succeeded) {
      continue;
    }
    ++successful_count;
    if (candidate.kind == "software_gpu") {
      successful_software_gpu = true;
    }
    if (candidate.backend != "cpu-matmul") {
      all_success_cpu_backend = false;
    }
  }
  if (successful_count == 0) {
    all_success_cpu_backend = false;
  }
  if (successful_software_gpu) {
    add_bottleneck(
        "emulation",
        "Successful software-GPU candidates execute on the host CPU; no "
        "physical GPU acceleration is measured.",
        "Candidate kinds and backends are reported in the candidate table.");
  }
  if (all_success_cpu_backend) {
    add_bottleneck(
        "backend-homogeneity",
        "Every successful candidate uses the same cpu-matmul backend, so "
        "architectural differences are composition differences rather than "
        "distinct physical engines.",
        "All successful candidates report backend 'cpu-matmul'.");
  }
  if (best != nullptr && best->id == "reference-serial" &&
      report.candidates.size() > 1) {
    add_bottleneck(
        "parallelism",
        "Additional threads or units did not beat the serial reference.",
        "Selected reference wall time: " +
            std::to_string(best->wall_time_us) + " us.");
  }
  const bool reference_measured =
      reference != nullptr && reference->succeeded;
  if (best != nullptr && reference_measured &&
      best->speedup_vs_reference < 1.1 && report.candidates.size() > 1) {
    add_bottleneck(
        "workload-granularity",
        "The measured workload is too small for architecture-level "
        "differences to dominate runtime.",
        "Best measured speedup over the serial reference: " +
            number(best->speedup_vs_reference) + "x.");
  }
  if (request.workload == "training" || request.workload == "fine-tuning") {
    add_bottleneck(
        "accelerator",
        "Training-class workloads expect accelerator capacity, but no "
        "physical accelerator backend exists.",
        "Workload class '" + request.workload +
            "' is mapped to CPU-backed software candidates only.");
  }

  if (!analysis.value().operation_executable) {
    add_unique(report.recommendations,
               "Implement and test a real kernel for operation '" +
                   analysis.value().operation + "' with dtype '" +
                   analysis.value().dtype +
                   "' before evaluating architectures for it.");
  }
  if (reference != nullptr && !reference->succeeded) {
    add_unique(report.recommendations,
               "The serial reference did not execute successfully; inspect "
               "its rejection reason before comparing candidates.");
  }
  if (best == nullptr) {
    add_unique(report.recommendations,
               "Inspect candidate rejection reasons and add an executable "
               "backend mapping before rerunning evolution.");
  } else if (best->kind == "software_gpu") {
    add_unique(report.recommendations,
               "Add a physical GPU backend and device-memory allocator before "
               "treating software-GPU results as accelerator evidence.");
  }
  if (best != nullptr && best->id == "reference-serial") {
    add_unique(report.recommendations,
               "Benchmark larger matrices or more memory-bound workloads; "
               "small workloads are dominated by fixed runtime overhead.");
  }
  if (all_success_cpu_backend) {
    add_unique(report.recommendations,
               "Add distinct operation kernels or backends so architectural "
               "alternatives can produce distinct measured behavior.");
  }
  if (request.matrix_size < 64) {
    add_unique(report.recommendations,
               "Repeat with a larger --matrix-size to give parallel and "
               "memory-placement strategies room to matter.");
  }
  add_unique(report.recommendations,
             "Treat this report as a local experimental measurement, not a "
             "portable performance guarantee.");
  add_unique(report.recommendations,
             "Use 'avant hardware execute' on a selected candidate to inspect "
             "its composition and execution report.");

  report.limitations = {
      "Candidate generation is a small rule-based space, not a general "
      "architecture search or autotuner.",
      "Every successful candidate still executes on host CPU kernels; no "
      "physical accelerator is measured.",
      "The recommendation is not applied. Construct or deploy a candidate "
      "only after explicit user approval.",
      "No physical GPU, distributed capacity, remote memory or asynchronous "
      "interconnect is implemented.",
      "Measured wall time is process-local and includes runtime and "
      "construction overhead.",
      "The workload class is intent metadata; model graphs, training loops "
      "and fine-tuning are not yet analyzed.",
  };

  return report;
}

std::string to_json(const EvolutionReport& report) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"schema\": " << json::quote(report.schema) << ",\n";
  out << "  \"generated_at\": " << json::quote(report.generated_at) << ",\n";
  out << "  \"maturity\": " << json::quote(report.maturity) << ",\n";
  out << "  \"request\": {\n";
  out << "    \"workload\": " << json::quote(report.request.workload) << ",\n";
  out << "    \"operation\": " << json::quote(report.request.operation)
      << ",\n";
  out << "    \"dtype\": " << json::quote(report.request.dtype) << ",\n";
  out << "    \"matrix_size\": " << report.request.matrix_size << ",\n";
  out << "    \"target_threads\": " << report.request.target_threads << ",\n";
  out << "    \"timeout_ms\": " << report.request.timeout_ms << "\n";
  out << "  },\n";
  out << "  \"analysis\": {\n";
  out << "    \"workload_class\": "
      << json::quote(report.analysis.workload_class) << ",\n";
  out << "    \"operation\": " << json::quote(report.analysis.operation)
      << ",\n";
  out << "    \"dtype\": " << json::quote(report.analysis.dtype) << ",\n";
  out << "    \"matrix_size\": " << report.analysis.matrix_size << ",\n";
  out << "    \"target_threads\": " << report.analysis.target_threads << ",\n";
  out << "    \"effective_cores\": " << number(report.analysis.effective_cores)
      << ",\n";
  out << "    \"effective_memory_bytes\": "
      << report.analysis.effective_memory_bytes << ",\n";
  out << "    \"working_set_bytes\": " << report.analysis.working_set_bytes
      << ",\n";
  out << "    \"operation_registered\": "
      << (report.analysis.operation_registered ? "true" : "false") << ",\n";
  out << "    \"operation_executable\": "
      << (report.analysis.operation_executable ? "true" : "false") << ",\n";
  out << "    \"backend_available\": "
      << (report.analysis.backend_available ? "true" : "false") << ",\n";
  out << "    \"parallel_opportunity\": "
      << (report.analysis.parallel_opportunity ? "true" : "false") << ",\n";
  out << "    \"observations\": ";
  write_strings(out, report.analysis.observations, "    ");
  out << "\n  },\n";
  out << "  \"reference_candidate\": "
      << json::quote(report.reference_candidate) << ",\n";
  out << "  \"recommended_candidate\": "
      << json::quote(report.recommended_candidate) << ",\n";
  out << "  \"recommendation_reason\": "
      << json::quote(report.recommendation_reason) << ",\n";
  out << "  \"recommendation_speedup\": "
      << number(report.recommendation_speedup) << ",\n";
  out << "  \"requires_user_approval\": "
      << (report.requires_user_approval ? "true" : "false") << ",\n";
  out << "  \"applied\": " << (report.applied ? "true" : "false")
      << ",\n";
  out << "  \"candidates\": [\n";
  for (std::size_t index = 0; index < report.candidates.size(); ++index) {
    write_candidate(out, report.candidates[index]);
    out << (index + 1 == report.candidates.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"bottlenecks\": [\n";
  for (std::size_t index = 0; index < report.bottlenecks.size(); ++index) {
    const auto& bottleneck = report.bottlenecks[index];
    out << "    {\n";
    out << "      \"category\": " << json::quote(bottleneck.category) << ",\n";
    out << "      \"detail\": " << json::quote(bottleneck.detail) << ",\n";
    out << "      \"evidence\": " << json::quote(bottleneck.evidence) << "\n";
    out << "    }"
        << (index + 1 == report.bottlenecks.size() ? "\n" : ",\n");
  }
  out << "  ],\n";
  out << "  \"recommendations\": ";
  write_strings(out, report.recommendations, "  ");
  out << ",\n";
  out << "  \"limitations\": ";
  write_strings(out, report.limitations, "  ");
  out << "\n";
  out << "}\n";
  return out.str();
}

}  // namespace avant
