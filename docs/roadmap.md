# AvanT roadmap

**Status:** `0.5.0` is the current release. Effective discovery, execution
lifecycle, process-local reservations, the host-memory engine, the construction
engine, the tensor compute engine and the experimental Architectural Evolution
Engine are available. The 0.4.0 baseline added the AHNR machine engine, the
versioned C ABI for Angius and TypeScript, Rust and C# bindings. The 0.5.0
increment adds effective CPU-quota handling, deterministic validation, measured
execution evidence, C ABI handle hardening, Android cross-build evidence and a
reproducible CPU reference baseline. The active mission is artificial
computational architecture construction. Planning contracts are implemented;
external-platform integration is on hold and is not part of AvanT 1.0. GPU,
distributed artificial capacity and later phases are proposed and require
explicit architecture decisions. The path to a stable CPU reference
artificial-hardware implementation is tracked in
[readiness-1.0.md](readiness-1.0.md).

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

**Phase 0 non-goals**

- Execution, GPU, memory engine, profiler, builder, daemon and external-platform integration.
  Execution and the host-memory engine are now implemented in Phase 1; the rest remain out of
  scope.

## 2.1 Phase 0.5 — Distribution and packaging (revised in 0.4.0)

**Goal:** consume AvanT as a native library or Python package without cloning the
repository.

**Implemented**

- [x] CMake package export and installed-consumer tests.
- [x] Versioned C ABI shared library and `AvanT::capi` target.
- [x] Native release archives with checksums and `avant.release/v1` manifest.
- [x] Python wheel and sdist built with scikit-build-core.
- [x] TypeScript, Rust and C# bindings over the C ABI, with CI jobs configured
  for Linux x86_64.
- [x] Release workflow with tests before packaging.
- [x] CLI, npm launcher and shell installer removed in 0.4.0.

**Still open**

- [ ] Linux ARM64 release artifacts.
- [ ] Windows ARM64, Android and Termux. The Android arm64-v8a library has a
  cross-build preset and cross-build evidence only; it is not a supported or
  runtime-verified platform. See [android-portability.md](android-portability.md).
- [ ] Native archive signatures/SBOM.
- [ ] Published TypeScript, Rust and C# packages with bundled native assets.
- [ ] Homebrew, apt, vcpkg or Conan packages after measured demand.

## 3. Phase 1 — CPU execution runtime (implemented for CPU)

**Goal:** execute a real, versioned test artifact on the host CPU with explicit lifecycle,
cancellation and measured timing.

**Implemented**

- [x] Minimal `runtime` with create/execute/shutdown.
- [x] Built-in deterministic `cpu-matmul` workload with a correctness checksum.
- [x] Threaded row-partitioned execution.
- [x] Measured wall time, process CPU time, normalized thread utilization and peak RSS.
- [x] `execute_device` and `Runtime` execution with JSON reports and resource rejection.
- [x] Explicit lifecycle states and structured reports.
- [x] Cooperative cancellation with `std::stop_token`.
- [x] Real timeout through cooperative cancellation.
- [x] Process-local CPU/RAM reservations with RAII release.
- [x] Tests for success, determinism, invalid workload, timeout, cancellation and release.
- [x] Host-memory allocation through one accounting engine.

**Still open**

- [ ] Versioned artifact format and loader.
- [ ] Shared cross-process or node-daemon reservations.
- [ ] Durable queued/starting/cancelling session state outside the process.
- [ ] Hardware-gated tests for every platform claim.

**Acceptance criteria**

- A test artifact runs on a Linux CPU and produces a verifiable result.
- Cancellation stops the workload within a documented bound.
- A failed start releases all reservations.
- Metrics carry `provenance = measured`.
- No GPU or simulated path is used.

**Non-goals**

- GPU, distributed execution, model compilation, autotuning.

## 4. Phase 2 — Platform-neutral planning contracts (implemented)

**Goal:** expose versioned capability and plan contracts that any caller can consume without
executing workloads.

**Implemented**

- `avant.fabric/v1` measured fabric contract through `discover_fabric()` and
  `create_fabric()`, plus bounded `avant.hardware/v1` artificial-pool definitions.
- Versioned planning request documents through the C++ and Python APIs.
- Contract tests with recorded fixtures.
- Clear, versioned reasons for feasible and rejected decisions.

**Acceptance criteria**

- A caller can request a plan for a CPU/RAM workload and receive a decision.
- GPU requests are rejected with a clear reason.
- No execution is claimed.
- Contract changes are versioned and tested.

**Non-goals**

- External platform adapters, dashboards, workload execution, artifact storage or billing.

## 4.1 Phase 2.5 — AI-native artificial hardware foundation (implemented)

**Goal:** make artificial devices, AI operations, profiles and builder validation concrete before
adding a GPU backend.

**Implemented**

- `avant.device/v1` artificial device report with lifecycle, provenance, mappings, operations,
  memory domains, backend status and limits.
- `cpu:0` executable device over measured CPU; `gpu:0` present and unavailable with zero capacity.
- Operation registry: matrix, element-wise, activation, reduction, transform, attention and
  normalization operations implemented on CPU.
- `avant.profile/v1` profiles for general compute, inference, training and fine-tuning.
- `avant.build/v1` builder that rejects unavailable GPU/VRAM, unknown operations, unsupported
  dtypes and over-capacity requests.
- Operation-aware planning and execution reports with device/backend identity.
- Device, profile and builder APIs through C++, Python and JSON contracts.
- [x] Official pybind11 bindings on Linux x86_64, with discovery, architecture
  compilation, tensors, workload execution, reports and evolution. macOS and
  Windows wheels remain open.

**Still open**

- [ ] A real GPU backend and device-memory allocator.
- [ ] Additional AI kernels.
- [ ] Live device telemetry.
- [ ] Machine-wide reservations.

## 4.2 Phase 2.6 — Artificial hardware construction engine (implemented for CPU-backed devices)

**Goal:** construct composable software-defined devices instead of only describing or
configuring them.

**Implemented**

- [x] `avant.architecture/v1` architecture definition.
- [x] Processing-unit composition with capability validation and honest backend mapping.
- [x] Host-memory construction with limits, RAII ownership and measured transfers.
- [x] Interconnect descriptors with mechanism, locality, synchronization and measured transfer.
- [x] FIFO execution queues and process-local scheduling validation.
- [x] `avant.compiled/v1` compilation/composition pipeline.
- [x] Device registry and execution validation.
- [x] CPU-backed artificial GPU composition with explicit `software_emulation: true`.
- [x] `compile_architecture` and `execute_workload` construction APIs.
- [x] Host-to-host memory transfers through a declared interconnect, with measured duration,
  derived bandwidth and destination verification.
- [x] `avant.transfer/v1` transfer evidence.
- [x] Unit-kind-aware memory routing: a workload only selects units connected to the selected
  memory space.
- [x] Node-level unit and memory-space affinity, with measured, verified input copies across
  declared host interconnects.
- [x] Behavioral tests for construction, rejection, execution, memory limits, registration,
  timeout cleanup, cross-space transfer and installed consumers.

**Still open**

- [x] Vector, reduction and transform kernels through the compute catalog.
- [x] Dependency-ready scheduling of independent workload nodes under a bounded
  worker budget.
- [ ] Physical GPU backends through the `ExecutionBackend` interface.
- [ ] Asynchronous queues and a concurrent multi-tenant scheduler.
- [ ] PCIe, NVLink and network interconnects.
- [ ] Distributed device construction and remote memory.
- [ ] Kernel generation or autotuning.

**Acceptance criteria**

- A valid architecture composes into an executable device and runs a real operation.
- Unsupported units, operations, dtypes, backends, memory and interconnects are rejected.
- A software GPU is never reported as physical GPU acceleration.
- A configured device is not operational until an execution succeeds.
- A failed or timed-out execution releases its resources and permits re-execution.

## 4.3 Phase 2.7 — Architectural Evolution Engine (experimental)

**Goal:** turn architecture construction into a measured design loop instead of a fixed
configuration.

**Implemented**

- [x] Workload analysis over measured effective CPU and memory capacity.
- [x] Rule-based candidate generation: serial reference, parallel CPU, software tensor GPU,
  wide software GPU and an optional hierarchical-memory probe.
- [x] Construction and real execution of every executable candidate.
- [x] Measured wall time, checksum, working set and speedup comparison.
- [x] Bottleneck categories for unsupported operations, parallelism, memory, emulation,
  backend homogeneity, workload granularity and missing accelerators.
- [x] `avant.evolution/v1` and `evolve_architecture`, including JSON output.
- [x] Bounded configurable mutation space: candidate limit, thread options, unit counts,
  queue depths and family switches.
- [x] Per-candidate mutation labels and a separate explicit `selection` object.
- [x] Unit tests plus CI JSON validation.

**Still open**

- [ ] Model-graph and operation-DAG analysis beyond the current single-operation probes.
- [x] Attention, reduction, element-wise, activation and normalization kernels through
  `avant.workload/v1`.
- [ ] Training loops, autograd and fine-tuning execution.
- [ ] Physical accelerator backends.
- [ ] Pruning, learned cost models and cross-run search history.
- [ ] Durable experiment history and cross-run regression tracking.
- [x] Measured host-memory transfer evidence through constructed interconnects.
- [ ] Queue-overhead evidence.

**Acceptance criteria**

- At least one candidate executes and the recommendation is based on measured wall time.
- Unsupported workloads produce a rejection report with an operation bottleneck.
- Software GPU candidates are labeled software emulation.
- No benchmark value is synthesized.
- The engine is labeled experimental in every machine-readable report.

## 4.3.1 Phase 2.7.1 — AHNR engine and C ABI (implemented in 0.4.0)

**Goal:** expose a coherent artificial-hardware machine contract and a native
integration surface for Angius.

**Implemented**

- [x] `avant.ahr/v1` machine specification with CPU units, memory spaces,
  software GPU/VRAM, storage profiles, interconnects and queues.
- [x] `avant.ahr-validation/v1` with separate physical, artificial, backed and
  unavailable capacity.
- [x] Explicit overcommit policy and rejection of unbacked capacity.
- [x] `avant.ahr-build/v1` and CPU-backed execution through the construction
  compiler.
- [x] Physical GPU rejection and software-emulation provenance.
- [x] Versioned C ABI with opaque handles, structure negotiation, status mapping
  and ownership rules.
- [x] C consumer, Rust fixture and installed-package C ABI verification.
- [x] Python bindings for AHNR machines.

**Still open**

- [ ] Physical accelerator backends.
- [ ] Storage allocation.
- [ ] macOS and Windows runtime verification of the Rust fixture.
- [ ] ABI stability beyond the tested surface.

## 4.4 Phase 2.8 — Artificial capacity fabric (planned)

**Goal:** compose multiple hosts, CPUs, GPUs and remote nodes into one artificial system without
double counting physical capacity.

**Planned**

- [ ] `avant.capacity/v1` local and remote capacity claims with measured/declared provenance.
- [ ] `avant.topology/v1` links, locality, latency, bandwidth and failure domains.
- [ ] `avant.system/v1` composed artificial systems and placement policy.
- [ ] Distributed memory and remote execution boundaries.
- [ ] Topology-aware scheduling and communication cost measurement.
- [ ] External callers consume versioned contracts without becoming an AvanT dependency.

**Acceptance criteria**

- Aggregated capacity never exceeds the sum of independently measured or explicitly declared
  capacity.
- Simulated and remote capacity remain distinguishable from local measured capacity.
- A multi-node plan states its topology, placement and failure assumptions.
- No distributed result is reported as local measured performance.

## 4.5 Phase 2.9 — Tensor compute engine (implemented on CPU)

**Goal:** execute a versioned operation graph over real host-backed tensors instead of a
single hard-coded matrix workload.

**Implemented**

- [x] Typed `f32`, `f64`, `i64` and `u64` host-backed tensors with explicit allocators.
- [x] Twenty operations: matmul, arithmetic, activations, reductions, transforms, softmax,
  layer normalization and attention.
- [x] `avant.workload/v1` graph parsing, dependency-ready execution and cycle
  rejection.
- [x] `avant.workload-execution/v1` reports with scheduler evidence, per-node
  unit, backend, dtype, shape, worker budget, wall time and checksum.
- [x] Heterogeneous tensor, vector, reduction and transform processing units.
- [x] Host-backed `tensor_memory`, `shared_memory` and `unified_memory` spaces.
- [x] Node-level unit and memory-space placement with measured cross-space transfers.
- [x] Cooperative cancellation, timeout, memory accounting and retained output values.
- [x] All-operation/all-dtype execution tests and bounded benchmark generation.

**Still open**

- [ ] Model-level graph import, operator fusion and autotuning.
- [ ] Training, autograd and checkpoint semantics.
- [ ] Fuzzing and large-document limits.
- [ ] Physical accelerator kernels.

## 4.6 Phase 2.10 — 1.0 maturation (planned)

**Goal:** make the CPU reference artificial-hardware implementation a stable release rather than
a collection of working components.

See [readiness-1.0.md](readiness-1.0.md) for the gate table and release progression. The
blocking work is public-API freeze, input fuzzing, concurrency stress tests, contract
fixtures, signed distribution artifacts and a reproducible performance study.

## 5. Phase 3 — First GPU backend (CUDA proposed)

**Goal:** discover a real NVIDIA GPU and execute a tested kernel through the backend contract.

This GPU phase is separate from the 2026-12-11 Android host feasibility study.
The Android cross-build evidence and unverified runtime items are recorded in
[android-portability.md](android-portability.md); Android is not a supported
platform and no GPU backend is claimed there.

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

## 6. Phase 4 — Memory engine (host domain implemented)

**Goal:** make allocation, pooling, transfer and accounting first-class.

**Implemented**

- [x] Host allocator with alignment and RAII ownership.
- [x] Current and peak allocation accounting.
- [x] Overflow-safe limits and OOM errors.
- [x] CPU runtime integration.
- [x] Tests for repeated allocation, release, limits and invalid ownership.

**Still open**

- [ ] Pinned, device, unified and peer allocators.
- [ ] Pools, fragmentation metrics and transfer primitives.
- [ ] Backend-specific memory lifetimes.
- [ ] Hardware-gated device-memory tests.

**Acceptance criteria**

- No host allocation can escape accounting.
- A failed allocation does not corrupt the engine.
- Host RAM is never reported as device memory.
- Unified memory remains unavailable until a real backend implements it.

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

**Partial implementation:** `avant.architecture/v1` and the construction engine now compile
CPU-backed compositions into validated executable devices. Physical GPU composition, broader
plan generation and artifact binding remain open.

**Compute layer (implemented ahead of this phase):** `avant::compute` executes
`avant.workload/v1` tensor graphs on CPU kernels through compiled host-backed
memory spaces. It provides typed tensors, an operation catalog, topological
execution, cancellation/timeout and `avant.workload-execution/v1` evidence.
Operator fusion, autotuning and artifact binding remain open.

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

## 9. Phase 7 — Distributed execution (research)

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

## 10. Cross-cutting work

| Area | Work |
| --- | --- |
| Portability | Windows/macOS discovery; compiler matrix |
| Packaging | Install/export tests; native archives; vcpkg/Conan evaluation; static/shared builds |
| Testing | Hardware-gated tests, contract fixtures, sanitizers, fuzzing |
| Security | Threat model, isolation, artifact verification, audit |
| Documentation | Keep status labels current; no capability inflation |
| Licensing | Review every dependency for Apache-2.0 compatibility |

## 11. What will not be promised

- Creating physical capacity.
- Host RAM as VRAM.
- Guaranteed cross-vendor performance.
- Transparent distributed execution without cost.
- Safe execution of untrusted workloads in-process.
- A GPU backend before real hardware tests pass.
- Cloud-provider, IaaS, virtual-machine rental, hosting or control-plane responsibilities.
- A mandatory external platform or external control plane.
