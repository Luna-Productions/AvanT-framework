# AvanT technical foundation report

> **Historical note (0.4.0):** the `avant` command-line product was removed.
> Command examples in this document describe the historical implementation and
> are retained as a record. This report predates ADR 0006 and ADR 0007, so its
> status table is historical rather than current: the AHNR engine and the
> versioned C ABI are now implemented, and ZipCloud remains on hold. Current
> interfaces are the C++ library, the versioned C ABI and the Python,
> TypeScript, Rust and C# bindings.


- **Project:** AvanT Compute Framework
- **Owner and maintainer:** Neko AI
- **Repository:** <https://github.com/Luna-Productions/AvanT-framework>
- **Report date:** 2026-12-05
- **Repository baseline:** `aa2e770` (initial empty repository) → foundation commit in this repository

## 1. Executive summary

AvanT is technically feasible as an independent C++ framework for **measuring, modelling,
configuring and coordinating** existing compute resources. The defensible first product is
not a system that manufactures CPUs or GPUs. It is a system that:

1. discovers and records real hardware capabilities and topology;
2. represents workload requirements and resource limits explicitly;
3. decides whether a requested configuration is feasible;
4. reserves and accounts for real resources;
5. executes through backends that target real hardware; and
6. reports measured results with provenance.

The proposed architecture is modular. The repository now implements **host and effective
capability discovery, feasibility planning, a measured CPU matrix-multiplication runtime with
cancellation and timeout, process-local reservations, a host-memory engine, a versioned
request document, a CPU-backed artificial hardware construction engine and an experimental
Architectural Evolution Engine**. Physical GPU discovery, device memory, pinned/unified/peer
memory, a machine-wide reservation service, profiling, physical GPU construction, distributed
capacity, the C ABI and a daemon remain proposed or research work.

The most important engineering decision is to keep the abstraction boundary honest:

> A logical device may partition, schedule or virtualize a physical device. It must never
> increase the physical capacity reported to a user.

## 2. Project scope and boundaries

### 2.1 In scope

- Physical device and topology discovery.
- Logical device and resource-pool abstractions.
- Workload requirement schemas and capability negotiation.
- Feasibility evaluation and placement planning.
- Resource reservation and explicit capacity accounting.
- Memory domains, allocation, pools, transfers and tracking.
- Execution lifecycle, cancellation and recovery through backends.
- Backend adapters for CPU and accelerators.
- Measurement, telemetry and bottleneck analysis.
- Experimental candidate architecture generation and measured comparison.
- Declarative compute configuration.
- Distributed placement only where a backend and transport make it real.

### 2.2 Out of scope for the framework

- Creating physical CPUs, GPUs, RAM or VRAM.
- Claiming host RAM is device VRAM.
- Presenting simulated capacity or performance as measured hardware capability.
- Identity, tenancy, billing, object storage and network provisioning.
- A model compiler or training framework. AvanT may integrate compiled artifacts and
  compiler toolchains; it does not replace TVM, IREE, LLVM, PyTorch or a training stack.
- A mandatory dependency on an external cloud platform, control plane or single model family.
- Guaranteeing performance portability across vendors without backend-specific work.

### 2.3 Product relationship

AvanT is independently usable. It must work on a workstation, a research cluster, a container
or a remote host without requiring an external control plane. External tools may consume its
versioned contracts, but they are optional consumers rather than dependencies.

## 3. Feasibility assessment

### 3.1 Technically feasible

- C++20 is a practical baseline for a portable systems framework; C++23 is the current ISO
  standard, but compiler and ABI coverage is less uniform.
- CMake target-based builds, presets and package exports are sufficient for a modern C++
  project.
- CPU and host-memory discovery are straightforward and were implemented and tested on Linux.
- CUDA, HIP, Vulkan Compute and SYCL each expose real device, memory and execution APIs.
- TVM and IREE demonstrate viable compiler/runtime separation and stable C-facing boundaries.
- A versioned JSON capability/planning contract is sufficient for a first integration.

### 3.2 Hard but feasible

- A backend abstraction that does not collapse to the lowest common denominator.
- Memory accounting across host RAM, device memory, unified/managed memory and peer memory.
- Topology-aware placement and multi-GPU coordination.
- Failure recovery and cancellation across asynchronous backends.
- Reproducible performance measurement on heterogeneous hardware.
- A stable C ABI and process boundary without leaking C++ implementation details.

### 3.3 Not feasible under the current assumptions

- Creating additional physical compute capacity through software.
- Treating host RAM as VRAM without an explicit, backend-supported memory model.
- Guaranteeing identical performance or semantics across all vendors.
- Executing arbitrary untrusted workloads safely inside the AvanT process.
- Transparent distributed execution with no communication or memory cost.
- Claiming GPU support before a real GPU backend is built and tested.

### 3.4 Main dependencies

- Compiler and standard-library support for the chosen C++ baseline.
- GPU vendor drivers, runtimes and SDKs for each backend.
- Operating-system facilities for isolation, affinity, memory locking and device access.
- A storage/artifact contract owned by the caller or an external platform, not AvanT.
- Benchmark hardware and a reproducible measurement method.

## 4. Proposed architecture

The conceptual modules from the project brief were evaluated and adjusted:

| Brief concept | Recommendation | Reason |
| --- | --- | --- |
| Core | Keep as `core` | Stable primitives; no hardware dependency |
| Runtime | Keep as `runtime` | Execution lifecycle and coordination |
| Compute | Split into `hardware` and `backends` | Discovery/capability is not execution |
| CPU Engine | Merge into `backends/cpu` | Avoid a parallel module hierarchy |
| GPU Engine | Merge into `backends/gpu` (CUDA, Vulkan, HIP, SYCL adapters) | Backend-specific, optional |
| Memory Engine | Keep as `memory` | Cross-cutting accounting and transfers |
| Scheduler | Keep as `scheduler` | Placement and feasibility are distinct from execution |
| Backend System | Keep as `backends` | Explicit vendor and driver boundary |
| Model Profiler | Keep as `profiler`, postpone implementation | Needs real execution and metrics first |
| Compute Builder | Keep as `builder`, postpone implementation | Declarative configuration should follow a stable plan schema |

A more detailed module map, dependency direction and lifecycle are in
[architecture.md](architecture.md).

### 4.1 Core invariants

1. Every reported capacity has a physical source or is explicitly tagged as virtual or
   simulated.
2. Host RAM and device memory are separate domains.
3. A reservation is explicit, owned and releasable.
4. A plan that cannot be satisfied is reported as infeasible with reasons.
5. No backend is advertised as available until it has been discovered and tested.
6. Performance numbers carry a measurement method and hardware provenance.
7. Untrusted workloads do not execute in the AvanT control process.

## 5. Technology choices

| Choice | Decision | Justification |
| --- | --- | --- |
| Language baseline | C++20 | Broad compiler support, concepts/ranges/`std::span`, stable ABI practice |
| Build | CMake 3.20+, presets, target-based | Portable, standard, package export support |
| Error model | `Status` / `Result<T>` in public API | Explicit failures; no exceptions across ABI boundaries |
| Serialization | JSON for external contracts | Language-neutral, inspectable, versionable |
| CPU backend | Standard C++ first; LLVM/OpenMP later | Lowest dependency, clear baseline |
| GPU backend order | CUDA first, then Vulkan/HIP/SYCL as justified | CUDA has the broadest AI ecosystem; portability backends follow |
| Memory | Explicit domains, pools and accounting | Avoids false unification and hidden oversubscription |
| Compiler stacks | TVM/IREE as references, not initial dependencies | Learn from HAL/runtime separation; do not copy architecture |
| Integration | Versioned local process/agent first | Isolation, language neutrality, no C#/C++ ABI coupling |

Details and sources are in [technology-evaluation.md](technology-evaluation.md).

## 6. Capability classification

| Capability | Classification | Evidence / note |
| --- | --- | --- |
| C++20/CMake build and install | **Verified and implemented** | Builds with GCC 14.2 and CMake 4.5.1 |
| Linux logical CPU discovery | **Verified and implemented** | `sysconf`, affinity mask |
| Linux effective CPU and memory | **Verified and implemented** | cgroup v1/v2, cpuset, quotas, fixtures |
| Linux host RAM total/available | **Verified and implemented** | `/proc/meminfo`, `sysinfo` fallback |
| Capability JSON schema `avant.capabilities/v1` | **Verified and implemented** | C++ and C ABI tests parse JSON |
| CPU/RAM feasibility planning | **Verified and implemented** | Advisory only; no reservation |
| GPU/VRAM request rejection | **Verified and implemented** | Fails closed with explanation |
| Windows/macOS CPU discovery | **Implemented, not verified here** | Native branches; requires CI runner results |
| GPU discovery | **Proposed** | Requires backend-specific probe |
| CPU execution runtime | **Implemented** | Built-in matrix workload and `avant.workload/v1` tensor graphs; lifecycle, cancellation, timeout, `avant.execution/v1` |
| Tensor compute engine | **Implemented on CPU** | Typed tensors, operation catalog, graph execution and `avant.workload-execution/v1` |
| Host memory engine | **Implemented** | Aligned allocation, accounting, CPU runtime integration |
| Scheduler reservations | **Implemented, process-local** | RAII lease; not machine-wide |
| Versioned request document | **Implemented** | `avant.request/v1`, `avant plan --request` |
| Profiler | **Proposed** | Needs runtime metrics |
| Artificial hardware construction | **Implemented for CPU-backed devices** | `avant.architecture/v1`, `avant.compiled/v1`, registry and execution validation |
| Artificial software GPU | **Implemented as CPU-backed software execution** | `software_emulation: true`; no physical GPU acceleration |
| Physical GPU construction | **Proposed** | Needs a real GPU backend and device-memory allocator |
| C ABI | **Proposed** | Contract sketch only |
| Local daemon / UDS API | **Proposed** | Not implemented |
| ZipCloud integration | **Proposed** | Architecture and contract in docs |
| Distributed execution | **Research required** | Transport, topology, failure model unresolved |
| Creating physical capacity | **Not feasible** | Out of scope by definition |
| RAM as VRAM | **Not feasible** | Separate memory domains required |
| Guaranteed cross-vendor performance | **Not feasible** | Requires measurement and tuning per backend |

## 7. Hardest engineering challenges

1. **Backend abstraction without a lowest common denominator.** CUDA, HIP, Vulkan and SYCL
   differ in memory, queues, synchronization and artifact formats. AvanT needs a small common
   contract plus backend-specific capability extensions.
2. **Memory correctness.** Fragmentation, alignment, peer access, unified memory semantics,
   pinned memory, OOM behavior and lifetime tracking are harder than kernel launch.
3. **Topology and placement.** NUMA, PCIe/NVLink, MIG instances, NUMA-aware host memory and
   multi-GPU communication determine real performance.
4. **Failure semantics.** Device loss, driver reset, cancellation, partial writes and
   checkpoint consistency must be explicit.
5. **Isolation.** Untrusted workloads need OS/container/VM isolation, device access control
   and resource limits. An in-process library cannot provide complete platform isolation.
6. **Performance claims.** Reproducible benchmarks need fixed hardware, software versions,
   warm-up, measurement method and variance reporting.
7. **ABI and packaging.** C++ ABI is not stable across compilers; a C ABI and process boundary
   are safer for external hosts.
8. **Hardware-dependent testing.** CI may not have GPUs. Tests must distinguish skipped
   hardware tests from passed tests and must never fake hardware results.

## 8. First milestone

### M1 — Capability and feasibility core

**Goal:** prove the resource model and honesty boundary before adding execution.

Included:

- Core `Status`, `Result<T>` and UTC timestamp utilities.
- Linux CPU and host-memory discovery.
- `avant.capabilities/v1` report with explicit limitations.
- Advisory CPU/RAM feasibility planner.
- Fail-closed GPU/VRAM handling.
- Former `doctor` and `plan` CLI commands (removed in 0.4.0).
- CMake build, install rules, CTest tests, documentation.

Excluded:

- Workload execution.
- GPU discovery or execution.
- Memory allocation or transfer.
- Reservations, leases or scheduler daemon.
- Profiler, builder and ZipCloud integration.

Acceptance criteria:

1. `cmake --preset dev`, `cmake --build --preset dev`, `ctest --preset dev` pass.
2. The build has no warnings under `-Wall -Wextra -Wpedantic`.
3. Capability JSON is valid and uses `avant.capabilities/v1`.
4. The report contains measured CPU/RAM and marks GPU unavailable.
5. A feasible CPU/RAM request returns exit code 0 and `cpu:0`.
6. An oversized request returns exit code 2 with a reason.
7. A GPU request returns exit code 2 and never reports GPU/VRAM capacity.
8. Documentation states what is implemented, proposed and infeasible.

The current repository satisfies this milestone. See [roadmap.md](roadmap.md) for later
milestones.

## 9. Initial repository structure

```
include/avant/core/          Public status, result and time types
include/avant/hardware/      CPU and capability discovery
include/avant/scheduler/     Feasibility planning
src/core/                    Core implementations
src/hardware/                Linux discovery and JSON report
src/scheduler/               Planner
tools/avant/                 Former CLI (removed in 0.4.0)
tests/                       CTest tests
docs/                        Architecture, research, integration, decisions
examples/                    Usage notes
cmake/                       Package config template
```

The brief's `runtime/`, `compute/`, `backends/`, `profiler/` and `builder/` directories were
not created empty. They will be added when their first real implementation and tests exist.

## 10. Risks and unresolved questions

| Risk / question | Impact | Current treatment |
| --- | --- | --- |
| GPU backend order (CUDA vs Vulkan first) | Schedule and portability | Proposed CUDA first; decision required |
| C ABI vs process boundary | Security, ABI, performance | Process/agent first; C ABI for trusted hosts |
| Unified memory semantics across vendors | Correctness and accounting | Do not treat as general VRAM; backend-specific |
| MIG/vGPU/partitioning support | Capacity and isolation claims | Research per vendor; never add capacity |
| Distributed transport and failure model | Scope explosion | Deferred until single-node runtime is proven |
| Windows/macOS discovery | Portability | Native branches exist; CI verification is still required |
| Artifact and checkpoint ownership | Integration complexity | ZipCloud or caller owns storage; AvanT consumes references |
| Benchmark hardware availability | Evidence quality | Require recorded hardware/software provenance |
| Untrusted workload isolation | Security | Platform + OS isolation; no in-process execution |
| License compatibility of future dependencies | Legal | Apache-2.0 project; review every dependency |

## 11. References

Primary documentation reviewed for this report (accessed 2026-12-05):

- ISO C++ current standard: <https://isocpp.org/std/the-standard>
- CMake `CXX_STANDARD`: <https://cmake.org/cmake/help/latest/prop_tgt/CXX_STANDARD.html>
- CUDA unified memory: <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/unified-memory.html>
- CUDA multi-GPU systems: <https://docs.nvidia.com/cuda/cuda-programming-guide/03-advanced/multi-gpu-systems.html>
- NVIDIA MIG introduction: <https://docs.nvidia.com/datacenter/tesla/mig-user-guide/latest/introduction.html>
- Vulkan compute shaders: <https://docs.vulkan.org/guide/latest/compute_shaders.html>
- HIP programming model: <https://rocm.docs.amd.com/projects/HIP/en/latest/understand/programming_model.html>
- SYCL 2020 specification: <https://registry.khronos.org/SYCL/specs/sycl-2020/html/sycl-2020.html>
- LLVM documentation: <https://llvm.org/docs/>
- Apache TVM architecture: <https://tvm.apache.org/docs/arch/index.html>
- TVM runtime: <https://tvm.apache.org/docs/arch/runtime.html>
- IREE CUDA HAL driver: <https://iree.dev/developers/design-docs/cuda-hal-driver>
- IREE deployment configurations: <https://iree.dev/guides/deployment-configurations>

These sources establish the technical facts used here. They do not imply that AvanT has
implemented the corresponding capability.
