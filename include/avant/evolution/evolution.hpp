// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "avant/construction/construction.hpp"
#include "avant/core/result.hpp"

namespace avant {

// A workload intent used to drive experimental architecture search. The
// workload class is intent metadata; it does not yet change kernel selection.
struct EvolutionRequest {
  std::string workload = "inference";
  std::string operation = "matmul";
  std::string dtype = "uint64";
  unsigned matrix_size = 128;
  // Zero selects a conservative default derived from measured effective CPU.
  unsigned target_threads = 0;
  std::uint64_t timeout_ms = 0;
};

struct WorkloadAnalysis {
  std::string workload_class;
  std::string operation;
  std::string dtype;
  unsigned matrix_size = 0;
  unsigned target_threads = 0;
  double effective_cores = 0.0;
  std::uint64_t effective_memory_bytes = 0;
  std::uint64_t working_set_bytes = 0;
  bool operation_registered = false;
  bool operation_executable = false;
  bool backend_available = false;
  bool parallel_opportunity = false;
  std::vector<std::string> observations;
};

struct CandidateArchitecture {
  std::string id;
  std::string strategy;
  std::string rationale;
  ArchitectureSpec spec;
};

struct CandidateMeasurement {
  std::string id;
  std::string strategy;
  std::string rationale;
  std::string kind;
  std::string backend;
  std::string state;
  bool compiled = false;
  bool executable = false;
  bool executed = false;
  bool succeeded = false;
  unsigned worker_threads = 0;
  std::uint64_t wall_time_us = 0;
  std::uint64_t cpu_time_us = 0;
  std::uint64_t checksum = 0;
  std::uint64_t working_set_bytes = 0;
  std::uint64_t memory_peak_bytes = 0;
  unsigned node_count = 0;
  double speedup_vs_reference = 0.0;
  std::vector<std::string> reasons;
  std::vector<std::string> warnings;
};

struct Bottleneck {
  std::string category;
  std::string detail;
  std::string evidence;
};

// Experimental report. It contains real local measurements, but the candidate
// space and selection policy are prototypes, not an autotuner or a guarantee.
struct EvolutionReport {
  std::string schema;
  std::string generated_at;
  std::string maturity = "experimental";
  EvolutionRequest request;
  WorkloadAnalysis analysis;
  std::vector<CandidateMeasurement> candidates;
  std::string reference_candidate;
  std::string recommended_candidate;
  std::string recommendation_reason;
  double recommendation_speedup = 0.0;
  // The engine never applies an architecture. A human or calling system must
  // explicitly accept the recommendation before constructing or deploying it.
  bool requires_user_approval = true;
  bool applied = false;
  std::vector<Bottleneck> bottlenecks;
  std::vector<std::string> recommendations;
  std::vector<std::string> limitations;
};

// Measures the local host and classifies the requested workload.
[[nodiscard]] Result<WorkloadAnalysis> analyze_workload(
    const EvolutionRequest& request);

// Generates a small, rule-based architecture space. Candidates are
// deterministic for the same analysis and measured host snapshot.
[[nodiscard]] std::vector<CandidateArchitecture> generate_candidates(
    const WorkloadAnalysis& analysis);

// Constructs, executes and compares every generated candidate using the
// existing construction engine and CPU runtime. All successful measurements
// are real process-local measurements.
[[nodiscard]] Result<EvolutionReport> evolve_architecture(
    const EvolutionRequest& request);

[[nodiscard]] std::string to_json(const EvolutionReport& report);

}  // namespace avant
