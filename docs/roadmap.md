# AvanT roadmap

**Status:** the 0.1.0 foundation is implemented. Later phases are proposed and require the
decisions in [integration-zipcloud.md](integration-zipcloud.md#13-decisions-requiring-approval).

## 1. Sequencing principles

- Prove the resource model before execution.
- Prove CPU execution before GPU execution.
- Prove single-node execution before distributed execution.
- Prove measurement before optimization.
- Do not add a backend to the available list until it discovers and executes a test workload.
- Do not add a UI or builder before the plan schema is stable.

## 2. Phase 0 — Foundation (implemented)

**Deliverables**

- C++20/CMake project, presets, install rules, tests.
- Core `Status`, `Result<T>`, UTC time.
- Linux CPU and host RAM discovery.
- `avant.capabilities/v1` JSON report.
- Advisory CPU/RAM planner.
- Fail-closed GPU/VRAM handling.
- Architecture, terminology, research, integration and decision documents.

**Acceptance criteria**

- Build and CTest pass.
- No warnings under `-Wall -Wextra -Wpedantic`.
- Capability JSON is valid and versioned.
- GPU requests are rejected with reasons.
- Documentation distinguishes implemented, proposed and infeasible.

**Non-goals**

- Execution, GPU, memory engine, profiler, builder, daemon, ZipCloud integration.

## 3. Phase 1 — CPU execution runtime

**Goal:** execute a real, versioned test artifact on the host CPU with explicit lifecycle,
cancellation and measured timing.

**Deliverables**

- A minimal `runtime` with session state machine.
- A CPU backend that executes a versioned artifact (for example a small vector-add or
  matrix-multiply test kernel) from a documented format.
- Explicit reservation of CPU cores and host memory.
- Cancellation and timeout.
- Measured wall time and memory high-water mark.
- CLI `avant run` with a plan-first mode.
- Tests for success, cancellation, invalid artifact and resource exhaustion.

**Acceptance criteria**

- A test artifact runs on a Linux CPU and produces a verifiable result.
- Cancellation stops the workload within a documented bound.
- A failed start releases all reservations.
- Metrics carry `provenance = measured`.
- No GPU or simulated path is used.

**Non-goals**

- GPU, distributed execution, model compilation, autotuning.

## 4. Phase 2 — Planning-only ZipCloud handshake

**Goal:** integrate the versioned capability and plan contracts with ZipCloud without executing
workloads.

**Deliverables**

- ZipCloud-side adapter that starts the AvanT agent and parses capability/plan JSON.
- `avant plan` input from a JSON file (in addition to CLI flags).
- Contract tests with recorded fixtures.
- Clear error mapping to ZipCloud job states.
- A ZipCloud UI/API path that shows feasible/infeasible and reasons.

**Acceptance criteria**

- ZipCloud can request a plan for a CPU/RAM workload and receive a decision.
- GPU requests are rejected with a clear reason.
- No execution is claimed.
- Contract changes are versioned and tested.

**Non-goals**

- Running the workload, storing artifacts, checkpoints, billing.

## 5. Phase 3 — First GPU backend (CUDA proposed)

**Goal:** discover a real NVIDIA GPU and execute a tested kernel through the backend contract.

**Deliverables**

- GPU device discovery and capability report.
- CUDA backend with context, stream, allocation and kernel launch.
- A test kernel with correctness checks and measured timing.
- GPU memory accounting separate from host RAM.
- MIG detection where available, with capacity sums bounded by physical capacity.
- Explicit failure when the driver or device is unavailable.
- Hardware test suite gated by an environment variable and skipped cleanly when absent.

**Acceptance criteria**

- A real GPU is discovered and reported with stable identity.
- A test kernel runs and matches a CPU reference within tolerance.
- Device memory is reported separately from host RAM.
- MIG instances never inflate total capacity.
- No fake GPU path exists in CI.

**Decision required:** CUDA vs Vulkan/HIP first. CUDA is proposed for ecosystem coverage;
Vulkan is proposed for vendor neutrality.

## 6. Phase 4 — Memory engine

**Goal:** make allocation, pooling, transfer and accounting first-class.

**Deliverables**

- Domain-aware allocators (host, pinned, device, peer).
- Pools and alignment rules.
- Transfer and synchronization primitives.
- Accounting: reserved, committed, peak, fragmentation.
- OOM diagnostics with domain and bytes.
- Tests for lifetime, double-free, leak detection and fragmentation.

**Acceptance criteria**

- No allocation can escape accounting.
- A failed allocation does not corrupt the pool.
- Host RAM is never reported as device memory.
- Unified memory is a named backend option, not a default.

## 7. Phase 5 — Profiler

**Goal:** measure real execution and report bottlenecks without invented numbers.

**Deliverables**

- Event and metric schema with provenance.
- CPU/GPU timeline capture.
- Memory high-water mark and transfer accounting.
- Export format (JSON first; optional Chrome trace).
- Comparison report with hardware/software provenance.
- No automatic recommendation until the measurement is validated.

**Acceptance criteria**

- Metrics are reproducible within a documented variance.
- Every metric has a source and timestamp.
- Simulated values are labeled.
- Benchmarks record hardware, driver, compiler and artifact versions.

## 8. Phase 6 — Compute builder

**Goal:** turn a declarative configuration into a validated plan.

**Deliverables**

- Versioned configuration schema.
- Validation and error messages.
- Plan generation from configuration.
- Examples for CPU, GPU and multi-device requests.
- Round-trip tests between configuration and plan.

**Acceptance criteria**

- Invalid configuration fails closed with actionable errors.
- A configuration cannot request unmeasured capacity.
- Generated plans are reproducible.
- The builder does not execute workloads.

## 9. Phase 7 — ZipCloud execution integration

**Goal:** run a workload inside a ZipCloud allocation with status, metrics, cancellation and
checkpoint references.

**Deliverables**

- ZipCloud workload manager integration.
- Artifact/dataset/checkpoint reference contract.
- Status and telemetry ingestion.
- Cancellation and cleanup.
- Usage metrics for billing.
- Security controls: unprivileged agent, device allowlist, cgroups, audit.

**Acceptance criteria**

- A job runs end-to-end in a ZipCloud allocation.
- Cancellation releases resources.
- Node loss follows the checkpoint/retry policy.
- No provider credentials reach AvanT.
- Multi-tenant isolation is tested before production.

## 10. Phase 8 — Distributed execution (research)

**Goal:** coordinate work across nodes only after single-node execution and transport are
proven.

**Research questions**

- Transport: MPI, NCCL, UCX, gRPC, custom?
- Topology discovery and placement.
- Collective operation semantics.
- Partial failure and checkpoint consistency.
- Fairness and preemption.
- Security boundaries between nodes.

**Acceptance criteria**

- A measured multi-node workload beats a single-node baseline for the target workload.
- Failure and recovery are tested.
- The system does not claim linear scaling without evidence.
- Operational complexity is documented.

## 11. Cross-cutting work

| Area | Work |
| --- | --- |
| Portability | Windows/macOS discovery; compiler matrix |
| Packaging | Install/export tests; vcpkg/Conan evaluation; static/shared builds |
| Testing | Hardware-gated tests, contract fixtures, sanitizers, fuzzing |
| Security | Threat model, isolation, artifact verification, audit |
| Documentation | Keep status labels current; no capability inflation |
| Licensing | Review every dependency for Apache-2.0 compatibility |

## 12. What will not be promised

- Creating physical capacity.
- Host RAM as VRAM.
- Guaranteed cross-vendor performance.
- Transparent distributed execution without cost.
- Safe execution of untrusted workloads in-process.
- A GPU backend before real hardware tests pass.
