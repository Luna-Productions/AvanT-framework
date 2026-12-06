# Architectural Evolution Engine

**Status:** experimental. The engine constructs real CPU-backed candidates and measures real
local execution. Candidate generation and selection are a rule-based prototype, not a general
autotuner or a model compiler.

The Architectural Evolution Engine is the first implementation of the loop described in
[artificial-computing-architecture.md](artificial-computing-architecture.md). It uses the
existing construction engine rather than creating a second device model or CLI.

## 1. Command

```bash
avant evolve [--workload ID] [--operation ID] [--dtype NAME]
             [--matrix-size N] [--threads N] [--timeout-ms N] [--json]
```

Example:

```bash
./build/dev/avant evolve --workload inference --matrix-size 128 --json
./build/dev/avant evolve --workload memory-intensive --matrix-size 256
./build/dev/avant evolve --workload attention --operation attention --matrix-size 64
```

The command is part of the existing `avant` binary. It does not create a second CLI.

### Workload labels

`general`, `inference`, `training`, `fine-tuning`, `attention`, `memory-intensive`.

The label is intent metadata in this prototype. It influences the candidate space (for example,
`memory-intensive` adds a hierarchical-memory probe), but it does not yet parse a model graph
or select a different kernel.

### Exit codes

| Code | Meaning |
| --- | --- |
| `0` | At least one candidate executed and a candidate was selected |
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
  - parallel CPU
  - software tensor GPU
  - wide software GPU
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
bottlenecks + recommendations + selection
      |
      v
avant.evolution/v1
```

All candidate execution goes through the existing `cpu-matmul` runtime. A candidate that
cannot be compiled or executed is retained in the report with its rejection evidence.

## 3. Candidate strategies

| Candidate | Composition | Purpose | Current limitation |
| --- | --- | --- | --- |
| `reference-serial` | One matrix unit, one thread | Measured baseline | CPU only |
| `parallel-cpu` | One matrix unit, measured threads | Tests host thread parallelism | Same CPU backend |
| `tensor-software-gpu` | One tensor unit, software provenance | Tests software-GPU composition | CPU execution, not GPU |
| `wide-tensor-software-gpu` | Two tensor units, one shared host memory, FIFO queue | Tests wider composition and queue depth | One synchronous request at a time |
| `hierarchical-host` | One matrix unit, two host memory spaces | Tests explicit memory hierarchy construction | Executor uses one staging space; no hierarchy speedup claimed |

The candidate space is deterministic for the same measured host snapshot. It is deliberately
small so the report stays explainable.

## 4. Measurement rules

- `wall_time_us`, `cpu_time_us`, `checksum` and `working_set_bytes` come from
  `avant.execution/v1` and the real CPU runtime.
- A candidate is `executed` only when an execution was attempted.
- A candidate is `succeeded` only when the execution report says the workload completed.
- `speedup_vs_reference` is `reference.wall_time_us / candidate.wall_time_us`.
- The selected candidate is the successful candidate with the lowest measured wall time. Ties
  prefer fewer worker threads.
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
| `backend-homogeneity` | Every successful candidate uses `cpu-matmul` |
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
    "timeout_ms": 0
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
  "reference_candidate": "reference-serial",
  "selected_candidate": "parallel-cpu",
  "selection_reason": "Selected 'parallel-cpu' because it produced the lowest measured wall time ...",
  "selected_speedup": 1.23,
  "candidates": [
    {
      "id": "reference-serial",
      "strategy": "serial-reference",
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
`selected_candidate: ""` means no architecture was selected.

## 7. What is implemented

- `include/avant/evolution/evolution.hpp` and `src/evolution/engine.cpp`.
- `avant_evolution` / `AvanT::evolution` CMake target.
- `avant evolve` command, help, completions and JSON output.
- Workload analysis, candidate generation, construction, execution and selection.
- Bottleneck and recommendation generation.
- Unit tests and CLI tests for success, unsupported operation and usage errors.
- CI JSON validation.

## 8. What is not implemented

- Model graph or operation-DAG analysis.
- Attention, reduction, element-wise, training or fine-tuning kernels.
- Physical GPU, CUDA, HIP, Vulkan or SYCL backends.
- Device-memory allocation or measured transfers between domains.
- Multi-node capacity composition, remote execution or distributed memory.
- Kernel generation, compilation or autotuning.
- Search over a large architecture space, mutation or learned cost models.
- Durable experiment history or cross-run regression tracking.

## 9. Next steps

1. Add `avant.workload/v1` graph intent and a real attention/reduction kernel or explicit
   rejection path.
2. Add measured memory-transfer and queue-overhead evidence to candidate reports.
3. Introduce `avant.capacity/v1` and topology-aware multi-node composition.
4. Add a physical accelerator backend and backend-gated hardware tests.
5. Replace the fixed candidate list with a search policy driven by measured bottlenecks.
6. Persist experiment records so architecture decisions can be compared over time.
