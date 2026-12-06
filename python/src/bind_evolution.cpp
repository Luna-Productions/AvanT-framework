// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "bindings.hpp"
#include "helpers.hpp"

namespace avant::python {

void bind_evolution(py::module_& module) {
  py::class_<EvolutionSearchSpace>(module, "EvolutionSearchSpace",
                                   "Bounded evolution search controls.")
      .def(py::init([](unsigned max_candidates,
                       std::vector<unsigned> thread_options,
                       std::vector<unsigned> unit_options,
                       std::vector<unsigned> queue_depth_options,
                       bool include_parallel, bool include_software_gpu,
                       bool include_wide_composition,
                       bool include_hierarchical_memory) {
             EvolutionSearchSpace search;
             search.max_candidates = max_candidates;
             search.thread_options = std::move(thread_options);
             search.unit_options = std::move(unit_options);
             search.queue_depth_options = std::move(queue_depth_options);
             search.include_parallel = include_parallel;
             search.include_software_gpu = include_software_gpu;
             search.include_wide_composition = include_wide_composition;
             search.include_hierarchical_memory = include_hierarchical_memory;
             return search;
           }),
           py::arg("max_candidates") = 8,
           py::arg("thread_options") = std::vector<unsigned>{},
           py::arg("unit_options") = std::vector<unsigned>{},
           py::arg("queue_depth_options") = std::vector<unsigned>{},
           py::arg("include_parallel") = true,
           py::arg("include_software_gpu") = true,
           py::arg("include_wide_composition") = true,
           py::arg("include_hierarchical_memory") = true)
      .def_readwrite("max_candidates", &EvolutionSearchSpace::max_candidates)
      .def_readwrite("thread_options", &EvolutionSearchSpace::thread_options)
      .def_readwrite("unit_options", &EvolutionSearchSpace::unit_options)
      .def_readwrite("queue_depth_options",
                     &EvolutionSearchSpace::queue_depth_options)
      .def_readwrite("include_parallel",
                     &EvolutionSearchSpace::include_parallel)
      .def_readwrite("include_software_gpu",
                     &EvolutionSearchSpace::include_software_gpu)
      .def_readwrite("include_wide_composition",
                     &EvolutionSearchSpace::include_wide_composition)
      .def_readwrite("include_hierarchical_memory",
                     &EvolutionSearchSpace::include_hierarchical_memory);

  py::class_<EvolutionRequest>(module, "EvolutionRequest",
                               "A workload intent for evolution.")
      .def(py::init([](std::string workload, std::string operation,
                       std::string dtype, unsigned matrix_size,
                       unsigned target_threads, std::uint64_t timeout_ms,
                       EvolutionSearchSpace search) {
             EvolutionRequest request;
             request.workload = std::move(workload);
             request.operation = std::move(operation);
             request.dtype = std::move(dtype);
             request.matrix_size = matrix_size;
             request.target_threads = target_threads;
             request.timeout_ms = timeout_ms;
             request.search = std::move(search);
             return request;
           }),
           py::arg("workload") = "inference",
           py::arg("operation") = "matmul", py::arg("dtype") = "uint64",
           py::arg("matrix_size") = 128, py::arg("target_threads") = 0,
           py::arg("timeout_ms") = 0,
           py::arg("search") = EvolutionSearchSpace{})
      .def_readwrite("workload", &EvolutionRequest::workload)
      .def_readwrite("operation", &EvolutionRequest::operation)
      .def_readwrite("dtype", &EvolutionRequest::dtype)
      .def_readwrite("matrix_size", &EvolutionRequest::matrix_size)
      .def_readwrite("target_threads", &EvolutionRequest::target_threads)
      .def_readwrite("timeout_ms", &EvolutionRequest::timeout_ms)
      .def_readwrite("search", &EvolutionRequest::search);

  py::class_<WorkloadAnalysis>(module, "WorkloadAnalysis",
                               "Measured workload classification.")
      .def_readonly("workload_class", &WorkloadAnalysis::workload_class)
      .def_readonly("operation", &WorkloadAnalysis::operation)
      .def_readonly("dtype", &WorkloadAnalysis::dtype)
      .def_readonly("matrix_size", &WorkloadAnalysis::matrix_size)
      .def_readonly("target_threads", &WorkloadAnalysis::target_threads)
      .def_readonly("effective_cores", &WorkloadAnalysis::effective_cores)
      .def_readonly("effective_memory_bytes",
                    &WorkloadAnalysis::effective_memory_bytes)
      .def_readonly("working_set_bytes",
                    &WorkloadAnalysis::working_set_bytes)
      .def_readonly("operation_registered",
                    &WorkloadAnalysis::operation_registered)
      .def_readonly("operation_executable",
                    &WorkloadAnalysis::operation_executable)
      .def_readonly("backend_available",
                    &WorkloadAnalysis::backend_available)
      .def_readonly("parallel_opportunity",
                    &WorkloadAnalysis::parallel_opportunity)
      .def_readonly("observations", &WorkloadAnalysis::observations);

  py::class_<CandidateArchitecture>(module, "CandidateArchitecture",
                                    "A generated candidate architecture.")
      .def_readonly("id", &CandidateArchitecture::id)
      .def_readonly("strategy", &CandidateArchitecture::strategy)
      .def_readonly("rationale", &CandidateArchitecture::rationale)
      .def_readonly("mutation", &CandidateArchitecture::mutation)
      .def_property_readonly(
          "spec",
          [](const CandidateArchitecture& candidate) { return candidate.spec; });

  py::class_<CandidateMeasurement>(module, "CandidateMeasurement",
                                   "Measured result for one candidate.")
      .def_readonly("id", &CandidateMeasurement::id)
      .def_readonly("strategy", &CandidateMeasurement::strategy)
      .def_readonly("rationale", &CandidateMeasurement::rationale)
      .def_readonly("mutation", &CandidateMeasurement::mutation)
      .def_readonly("kind", &CandidateMeasurement::kind)
      .def_readonly("backend", &CandidateMeasurement::backend)
      .def_readonly("state", &CandidateMeasurement::state)
      .def_readonly("compiled", &CandidateMeasurement::compiled)
      .def_readonly("executable", &CandidateMeasurement::executable)
      .def_readonly("executed", &CandidateMeasurement::executed)
      .def_readonly("succeeded", &CandidateMeasurement::succeeded)
      .def_readonly("worker_threads",
                    &CandidateMeasurement::worker_threads)
      .def_readonly("wall_time_us", &CandidateMeasurement::wall_time_us)
      .def_readonly("cpu_time_us", &CandidateMeasurement::cpu_time_us)
      .def_readonly("checksum", &CandidateMeasurement::checksum)
      .def_readonly("working_set_bytes",
                    &CandidateMeasurement::working_set_bytes)
      .def_readonly("memory_peak_bytes",
                    &CandidateMeasurement::memory_peak_bytes)
      .def_readonly("node_count", &CandidateMeasurement::node_count)
      .def_readonly("speedup_vs_reference",
                    &CandidateMeasurement::speedup_vs_reference)
      .def_readonly("reasons", &CandidateMeasurement::reasons)
      .def_readonly("warnings", &CandidateMeasurement::warnings);

  py::class_<Bottleneck>(module, "Bottleneck",
                         "A measured or inferred bottleneck.")
      .def_readonly("category", &Bottleneck::category)
      .def_readonly("detail", &Bottleneck::detail)
      .def_readonly("evidence", &Bottleneck::evidence);

  py::class_<EvolutionSelection>(module, "EvolutionSelection",
                                 "Explicit user-controlled candidate selection.")
      .def_readonly("candidate", &EvolutionSelection::candidate)
      .def_readonly("applied", &EvolutionSelection::applied)
      .def_readonly("requires_user_approval",
                    &EvolutionSelection::requires_user_approval)
      .def_readonly("reason", &EvolutionSelection::reason);

  py::class_<EvolutionReport>(module, "EvolutionReport",
                              "Experimental architecture evolution report.")
      .def_readonly("schema", &EvolutionReport::schema)
      .def_readonly("generated_at", &EvolutionReport::generated_at)
      .def_readonly("maturity", &EvolutionReport::maturity)
      .def_readonly("request", &EvolutionReport::request)
      .def_readonly("analysis", &EvolutionReport::analysis)
      .def_readonly("search", &EvolutionReport::search)
      .def_readonly("candidates", &EvolutionReport::candidates)
      .def_readonly("mutations", &EvolutionReport::mutations)
      .def_readonly("reference_candidate",
                    &EvolutionReport::reference_candidate)
      .def_readonly("recommended_candidate",
                    &EvolutionReport::recommended_candidate)
      .def_readonly("recommendation_reason",
                    &EvolutionReport::recommendation_reason)
      .def_readonly("recommendation_speedup",
                    &EvolutionReport::recommendation_speedup)
      .def_readonly("selection", &EvolutionReport::selection)
      .def_readonly("requires_user_approval",
                    &EvolutionReport::requires_user_approval)
      .def_readonly("applied", &EvolutionReport::applied)
      .def_readonly("bottlenecks", &EvolutionReport::bottlenecks)
      .def_readonly("recommendations", &EvolutionReport::recommendations)
      .def_readonly("limitations", &EvolutionReport::limitations)
      .def("to_json", [](const EvolutionReport& report) {
        return avant::to_json(report);
      })
      .def("__repr__", [](const EvolutionReport& report) {
        return "EvolutionReport(recommended='" +
               report.recommended_candidate + "', candidates=" +
               std::to_string(report.candidates.size()) + ")";
      });

  module.def(
      "analyze_workload",
      [](const EvolutionRequest& request) {
        return take(analyze_workload(request));
      },
      py::arg("request"), py::call_guard<py::gil_scoped_release>(),
      "Classify a workload and return the measured analysis.");

  module.def(
      "generate_default_candidates",
      [](const WorkloadAnalysis& analysis) {
        return generate_default_candidates(analysis);
      },
      py::arg("analysis"),
      "Generate the default candidate set without measuring it.");

  module.def(
      "generate_candidates",
      [](const WorkloadAnalysis& analysis,
         const EvolutionSearchSpace& search) {
        return generate_candidates(analysis, search);
      },
      py::arg("analysis"), py::arg("search") = EvolutionSearchSpace{},
      "Generate candidates under explicit bounded search controls.");

  module.def(
      "evolve_architecture",
      [](const EvolutionRequest& request) {
        return take(evolve_architecture(request));
      },
      py::arg("request"), py::call_guard<py::gil_scoped_release>(),
      "Construct, execute and compare candidate architectures. The engine "
      "only recommends; it never applies a candidate.");

  module.def(
      "evolve",
      [](const EvolutionRequest& request) {
        return take(evolve_architecture(request));
      },
      py::arg("request"), py::call_guard<py::gil_scoped_release>(),
      "Alias for evolve_architecture.");
}

}  // namespace avant::python
