# Architectural Evolution Engine

**Status:** experimental. The engine constructs real CPU-backed candidates and measures real
local execution. Candidate generation and recommendation are a rule-based prototype, not a
general autotuner or a model compiler. The engine never applies a recommendation without
explicit user approval.

The Architectural Evolution Engine is the first implementation of the loop described in
[artificial-computing-architecture.md](artificial-computing-architecture.md). It uses the
existing construction engine rather than creating a second device model or CLI.

## 1. Command

```bash
avant evolve [--workload ID] [--operation ID] [--dtype NAME]
             [--matrix-size N] [--threads N] [--timeout-ms N]
             [--max-candidates N] [--thread-options LIST]
             [--unit-options LIST] [--queue-depths LIST]
             [--no-parallel] [--no-software-gpu] [--no-wide]
             [--no-hierarchical] [--json]
```

Examples:

```bash
./build/dev/avant evolve --workload inference --matrix-size 128 --json
./build/dev/avant evolve --workload memory-intensive --matrix-size 256
./build/dev/avant evolve --workload attention --operation attention --dtype f64 --matrix-size 64
./build/dev/avant evolve --matrix-size 64 --max-candidates 6 \
  --thread-options 1,2,4 --unit-options 1,2 --queue-depths 1,4 --json
./build/dev/avant evolve --matrix-size 64 --no-software-gpu --no-parallel
```

`--max-candidates` is bounded to `1..32`. List options are comma-separated positive
integers; values are clamped to measured CPU capacity and unit counts are bounded to `1..16`.
Omitting all search options preserves the legacy candidate set.

The command is part of the existing `avant` binary. It does not create a second CLI.

### Workload labels

`general`, `inference`, `training`, `fine-tuning`, `attention`, `memory-intensive`.

The label is intent metadata in this prototype. It influences the candidate space (for example,
`memory-intensive` adds a hierarchical-memory probe), but it does not yet parse a model graph
or select a different kernel.

### Exit codes

| Code | Meaning |
| --- | --- |
| `0` | At least one candidate executed and a recommendation was produced |
| `2` | No candidate was executable, so no execution was attempted |
| `3` | At least one candidate was executed but none succeeded |
| `64` | Usage error |
| `70` | Internal error |

## 2. Pipeline

```text
EvolutionRequest
      |
      v
analyze_workload()
  - measured effective CPU and memory
  - operation/dtype/backend availability
  - working-set estimate
  - thread and parallelism heuristic
      |
      v
generate_candidates()
  - serial reference
  - parallel CPU (one candidate per thread option)
  - software tensor GPU (unit count x queue depth)
  - wide software GPU (legacy default space)
  - hierarchical host memory (memory-intensive only)
      |
      v
for each candidate:
  compile_architecture()
  register_device()
  execute_device()
      |
      v
compare measured wall time
      |
      v
bottlenecks + recommendation + approval gate
      |
      v
avant.evolution/v1
```

Candidate execution goes through the existing construction runtime: `cpu-matmul` for the
legacy integer matrix path and `cpu-kernel` for tensor operation graphs. A candidate that
cannot be compiled or executed is retained in the report with its rejection evidence.

## 3. Candidate strategies

| Candidate | Composition | Purpose | Current limitation |
| --- | --- | --- | --- |
| `reference-serial` | One operation-appropriate unit, one thread | Measured baseline | CPU only |
| `parallel-cpu` | One operation-appropriate unit, measured threads | Tests host thread parallelism | Same CPU backend |
| `tensor-software-gpu` | One tensor unit, software provenance | Tests software-GPU composition | CPU execution, not GPU |
| `wide-tensor-software-gpu` | Two tensor units, one shared host memory, FIFO queue | Tests wider composition and queue depth | One synchronous request at a time |
| `hierarchical-host` | One operation-appropriate unit, two host memory spaces | Tests explicit memory hierarchy construction | Executor uses one staging space; no hierarchy speedup claimed |

The unit kind follows the requested operation: matrix for `matmul`, vector for element-wise
and activation work, reduction for reductions, transform for layout changes, tensor for
attention and normalization, and general for operations outside the specialized catalog.
Architecture documents may also declare `specialized` units with an explicit operation set.
The backend follows the operation set: `cpu-matmul` for the legacy integer matrix path,
`cpu-kernel` for tensor graphs.

The candidate space is deterministic for the same measured host snapshot. It is deliberately
bounded so the report stays explainable. Explicit search options add named mutations such as
`threads=4`, `units=2,threads_per_unit=2,queue_depth=4` and `memory_spaces=2`; the legacy
candidate set keeps stable IDs and uses its strategy name as the mutation label.

## 4. Measurement rules

- `wall_time_us`, `cpu_time_us`, `checksum`, `working_set_bytes` and
  `memory_peak_bytes` come from the real execution report.
- A candidate is `executed` only when an execution was attempted.
- A candidate is `succeeded` only when the execution report says the workload completed.
- `speedup_vs_reference` is `reference.wall_time_us / candidate.wall_time_us`.
- The recommended candidate is the successful candidate with the lowest measured wall time.
  Ties prefer fewer worker threads.
- If the serial reference fails, speedup is `0` and the report recommends inspecting the
  reference rejection.
- No benchmark value is synthesized, estimated or copied from a table.

Small matrix sizes are dominated by fixed overhead. The report explicitly warns when the best
speedup is below `1.1x` or when the serial reference wins.

## 5. Bottleneck categories

The current engine reports these categories:

| Category | Meaning |
| --- | --- |
| `operation` | The requested operation/dtype has no executable kernel |
| `parallelism` | Measured CPU capacity or candidate parallelism is too small, or extra threads did not help |
| `memory` | Estimated working set exceeds measured effective host memory |
| `emulation` | A software-GPU candidate succeeded, but execution was on the CPU |
| `backend-homogeneity` | Every successful candidate uses a host CPU backend |
| `workload-granularity` | Architecture differences are below measurement relevance |
| `accelerator` | Training or fine-tuning expects an accelerator that is unavailable |

These are explanations, not performance guarantees. A future engine should attach measured
counters, transfer costs and topology evidence.

## 6. Report contract

`avant.evolution/v1` is additive. Example shape:

```json
{
  "schema": "avant.evolution/v1",
  "generated_at": "2026-12-05T00:00:00Z",
  "maturity": "experimental",
  "request": {
    "workload": "inference",
    "operation": "matmul",
    "dtype": "uint64",
    "matrix_size": 128,
    "target_threads": 0,
    "timeout_ms": 0,
    "search": {
      "max_candidates": 8,
      "thread_options": [],
      "unit_options": [],
      "queue_depth_options": [],
      "include_parallel": true,
      "include_software_gpu": true,
      "include_wide_composition": true,
      "include_hierarchical_memory": true
    }
  },
  "analysis": {
    "workload_class": "inference",
    "operation": "matmul",
    "dtype": "uint64",
    "matrix_size": 128,
    "target_threads": 4,
    "effective_cores": 4.0,
    "effective_memory_bytes": 14022103040,
    "working_set_bytes": 393216,
    "operation_registered": true,
    "operation_executable": true,
    "backend_available": true,
    "parallel_opportunity": true,
    "observations": ["..."]
  },
  "search": {
    "max_candidates": 8,
    "thread_options": [],
    "unit_options": [],
    "queue_depth_options": [],
    "include_parallel": true,
    "include_software_gpu": true,
    "include_wide_composition": true,
    "include_hierarchical_memory": true
  },
  "mutations": ["base", "parallel-reference", "software-tensor"],
  "reference_candidate": "reference-serial",
  "recommended_candidate": "parallel-cpu",
  "recommendation_reason": "Recommended 'parallel-cpu' because it produced the lowest measured wall time ...",
  "recommendation_speedup": 1.23,
  "selection": {
    "candidate": "",
    "applied": false,
    "requires_user_approval": true,
    "reason": "No candidate was selected; the recommendation requires user approval."
  },
  "requires_user_approval": true,
  "applied": false,
  "candidates": [
    {
      "id": "reference-serial",
      "strategy": "serial-reference",
      "mutation": "base",
      "kind": "cpu",
      "backend": "cpu-matmul",
      "state": "completed",
      "compiled": true,
      "executable": true,
      "executed": true,
      "succeeded": true,
      "worker_threads": 1,
      "wall_time_us": 1234,
      "cpu_time_us": 1200,
      "checksum": 123456789,
      "working_set_bytes": 393216,
      "memory_peak_bytes": 393216,
      "node_count": 1,
      "speedup_vs_reference": 1.0,
      "reasons": [],
      "warnings": []
    }
  ],
  "bottlenecks": [
    {
      "category": "backend-homogeneity",
      "detail": "Every successful candidate uses the same cpu-matmul backend ...",
      "evidence": "All successful candidates report backend 'cpu-matmul'."
    }
  ],
  "recommendations": ["..."],
  "limitations": ["..."]
}
```

Fields are additive; consumers must ignore unknown members. A report with
`recommended_candidate: ""` means no architecture was recommended. `selection` is always
empty in this build because evolution never selects or applies a candidate on its own;
`applied` is always `false` and `requires_user_approval` is always `true`.

## 7. What is implemented

- `include/avant/evolution/evolution.hpp` and `src/evolution/engine.cpp`.
- `avant_evolution` / `AvanT::evolution` CMake target.
- `avant evolve` command, help, completions and JSON output.
- Workload analysis, candidate generation, construction, execution and recommendation.
- Bottleneck and recommendation generation.
- Unit tests and CLI tests for success, unsupported operation and usage errors.
- CI JSON validation.

## 8. What is not implemented

- Model graph or operation-DAG analysis.
- Training, fine-tuning and autograd kernels.
- Physical GPU, CUDA, HIP, Vulkan or SYCL backends.
- Device-memory allocation or measured transfers between domains.
- Multi-node capacity composition, remote execution or distributed memory.
- Kernel generation, compilation or autotuning.
- Search over a large architecture space, mutation or learned cost models.
- Durable experiment history or cross-run regression tracking.

## 9. Next steps

1. Add measured memory-transfer and queue-overhead evidence to candidate reports.
2. Add explicit approval and apply steps so a recommendation can be promoted to a registered
   device without bypassing the construction compiler.
3. Introduce `avant.capacity/v1` and topology-aware multi-node composition.
4. Add a physical accelerator backend and backend-gated hardware tests.
5. Replace the fixed candidate list with a search policy driven by measured bottlenecks.
6. Persist experiment records so architecture decisions can be compared over time.
