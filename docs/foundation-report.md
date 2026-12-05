# AvanT technical foundation report

Version 0.1.0 · Neko AI · 2026-12-05

This report is the deliverable of the first assignment: verify the repository
and permissions, assess feasibility, research the relevant technologies,
propose an architecture, identify the hardest problems, define a first
milestone, and leave behind a foundation that does not overstate what it can
do.

Everything below is reproducible from the repository. Where a statement depends
on hardware that was not available, it says so.

---

## 1. Executive summary

**Verdict: the vision is feasible, with one part of it that must be stated
carefully and one part that is not feasible at all.**

- Feasible now, and implemented in this commit: discovering what a host really
  offers (CPU topology, memory, CUDA/HIP/Vulkan presence), modelling allocations
  as validated quotas with isolation guarantees, and reporting all of it in a
  machine-readable form that cannot claim capacity the hardware does not have.
- Feasible next: real CPU execution with per-allocation accounting (M1b), then
  GPU execution through vendor runtimes using precompiled artifacts (M3).
- Research: cross-vendor portable kernels, profiler recommendations, and
  distributed execution.
- Not feasible: creating physical CPUs, GPUs, RAM or VRAM in software, and
  arbitrary GPU partitioning. The first is permanently out of scope; the second
  is limited to the geometries the hardware and driver expose.

The framework is therefore positioned as a **compute configuration and
accounting layer over existing hardware**, not as a hardware virtualization
product. That position is defensible, testable, and useful: the gap it fills is
the one between "the driver says there is a GPU" and "this workload is allowed
to use exactly this much of it, with exactly this guarantee".

**What exists after this commit:** 2,930 lines of C++ across 35 files, 17 CTest
cases, a capability ledger where `implemented` requires a named test, and
documentation that separates verified facts from assumptions. No execution
backend, and the report says so on every backend it lists.

---

## 2. Repository verification and permissions

Verified through the GitHub API on 2026-12-05:

| Check | Result |
| --- | --- |
| `g3stavo73/AvanT` | **Does not exist** (`404 Not Found`) |
| `g3stavo73/AvanT-framework` | Exists, public, default branch `main`, created 2026-12-05T17:23:19Z |
| Permissions on `AvanT-framework` | `admin`, `maintain`, `push`, `triage`, `pull` |
| Existing content before this work | `LICENSE` (Apache-2.0) and a one-line `README.md` |
| Repository creation permission | Not exercised. The token has admin on the existing repository; a separate account-level create-repo permission was not verified. |

**Decision:** the foundation is delivered to the existing repository,
`https://github.com/g3stavo73/AvanT-framework`. No second repository was
created, because two public repositories with the same content would confuse
users and CI, and because repository creation permission was not verified.

**Open item (Q1):** the requested name was `g3stavo73/AvanT`. Renaming
`AvanT-framework` to `AvanT` is a single owner-authorized operation that keeps
GitHub redirects for the old URL. This is recorded in
[risks.md](risks.md#4-open-questions) rather than performed unilaterally,
because a rename affects existing clones, badges and links.

---

## 3. Scope and boundaries

**AvanT is** the layer between discovered hardware and a running workload:
inventory, resource modelling, allocation accounting, placement, measurement,
and declarative configuration.

**AvanT is not:**

| Not this | Why |
| --- | --- |
| A hardware creator or emulator | Cannot create physical capacity; emulation is a different product with different semantics |
| A tensor compiler | TVM, IREE, XLA, Triton and vendor toolchains own that problem |
| A hypervisor | Requires kernel-level work and a different security model |
| A cluster orchestrator | It should run under Slurm or Kubernetes, not replace them |
| A ZipCloud component | ZipCloud may be one execution environment; AvanT runs with no ZipCloud present |
| A Neko-model-specific runtime | Neko AI models are test workloads, not the design target |

Full detail: [scope.md](scope.md).

---

## 4. Feasibility assessment

Classification follows the requested five categories, mapped to the ledger's
maturity values.

### 4.1 Verified and implemented

| Area | Evidence |
| --- | --- |
| Host CPU topology (model, physical/logical cores, NUMA, selected ISA flags) | `test:host.topology_linux` |
| Host memory inventory (total, available, page size, 2 MiB huge pages) | `test:host.memory_linux` |
| Logical device quota validation (memory never oversubscribed, fractions bounded, isolation required) | `test:device_catalog.rejects_overcommit`, `test:device_catalog.isolation_required` |
| Capability ledger with mandatory evidence | `test:capability.ledger_invariants` |
| Documentation/code consistency for capability claims | `test:capability.docs_in_sync` |
| Deterministic JSON report with schema version and escaping | `test:report.json_escaping`, `test:cli.json_schema` |
| Session lifecycle (`created → probing → ready → closed`) | `test:session.lifecycle` |
| Error model without exceptions on the API surface | `test:error.result_and_format` |

### 4.2 Partially implemented

| Area | What works | What is missing |
| --- | --- | --- |
| CUDA discovery | Driver API loaded with `dlopen`; `cuInit`, device count, name, memory, compute capability; driver version | Success path never executed (no CUDA hardware in CI). MIG/MPS state not detected, so isolation is reported as `shared_time_sliced` |
| HIP discovery | Runtime loaded with `dlopen`; device count, name, memory, runtime version | Success path never executed (no ROCm hardware). Compute capability and partition modes not queried |
| Vulkan discovery | Loader presence and loader API version (1.4.309 observed on the dev host) | Physical device enumeration and queue-family inspection not implemented |
| Host discovery on non-Linux | Logical core count | Memory, NUMA and ISA inventory; reported as `partial` with a note |

### 4.3 Proposed (designed, no code)

| Area | Milestone |
| --- | --- |
| CPU execution backend with accounting | M1b |
| Memory pools with hard limits | M1b (host), M2 (pinned/device) |
| Scheduler admission and placement | M2 |
| GPU execution through vendor runtimes | M3 |
| Host/device transfer tracking | M3 |
| Profiler measurement with provenance | M4 |
| Declarative configuration producing a validated plan | M4 |

### 4.4 Research required

| Area | Why it is not a design yet |
| --- | --- |
| Cross-vendor portable kernel artifacts | SPIR-V is the only candidate; feature coverage and driver quality are unverified |
| Profiler recommendations (bottleneck classification) | No validated model; a recommendation without a model is a guess |
| Distributed execution | Transport, scheduling ownership and failure semantics are unresolved |
| Managed-memory accounting | Oversubscription fails at access time; behaviour must be measured per platform |
| MPS SM% as a meaningful QoS control for AI workloads | Requires an interference benchmark |
| SYCL as an input format | Requires a compiler toolchain decision and per-device measurement |

### 4.5 Not feasible under the current assumptions

| Claim | Status | Reason |
| --- | --- | --- |
| Create physical CPUs, GPUs, RAM or VRAM in software | `not_feasible` | Not a software capability. Permanent non-goal |
| Present a logical device as additional hardware capacity | `not_feasible` | Contradicts the accounting model and misleads users |
| Report RAM as VRAM | `not_feasible` | Different capacity, bandwidth and failure modes |
| Arbitrary GPU partitioning into N equal slices | `not_feasible` | Partition geometries are fixed by hardware and driver (e.g. MIG profiles) |
| Guarantee isolation with MPS alone | `not_feasible` | NVIDIA documents MPS as lacking error isolation; only MIG/exclusive provide it |
| Present simulated performance as measured | `not_feasible` | Would invalidate every benchmark the project publishes |

### 4.6 Verdict per major subsystem

| Subsystem | Verdict | Confidence |
| --- | --- | --- |
| Inventory and accounting | Feasible, mostly done | High — running on real hosts |
| Quota and isolation model | Feasible, done as validation logic | High — enforced and tested |
| CPU execution | Feasible, next | High — no external dependency |
| GPU execution | Feasible, conditional on hardware and artifact validation | Medium — depends on access to devices |
| Portable cross-vendor execution | Research | Low — no evidence yet |
| Profiling | Feasible; recommendations research | Medium |
| Distributed | Feasible but large; post-1.0 | Low |

---

## 5. Proposed architecture

Full detail: [architecture.md](architecture.md).

### 5.1 Layers

```text
L5  planner/ (compute builder)      profiler/ (telemetry, advisor)
L4  scheduler/ (admission, placement)
L3  runtime/   (session, plan execution)
L2  backends/  (vendor discovery, execution adapters)
L1  compute/   (device model, catalog)   memory/ (domains, pools, transfers)
L0  core/      (types, errors, ledger, report)
```

A module may include lower layers only. Backends never see runtime types;
schedulers never see vendor headers.

### 5.2 Module responsibilities

| Module | Responsibility | Exists |
| --- | --- | --- |
| `core` | Errors, version, capability ledger, device value types, report serialization | Yes |
| `compute` | Physical/logical device model, quota validation, host probe | Yes |
| `backends` | Vendor discovery (now), execution adapters (M3) | Yes (discovery) |
| `runtime` | Session lifecycle; plan execution later | Yes (lifecycle) |
| `memory` | Memory domains, pools, transfers, accounting | M2 |
| `scheduler` | Admission control, placement, queueing | M2 |
| `profiler` | Measurements with provenance; advisor | M4 |
| `planner` | Declarative config → validated `ComputePlan` | M4 |

### 5.3 Changes to the proposed module list

| Proposal | Decision | Reason |
| --- | --- | --- |
| Memory Engine as a sub-area of compute | Promoted to its own `memory/` module | Used by CPU, GPU and scheduler; not a detail of device modelling |
| Model Profiler | Split into telemetry and advisor | Measurement is engineering; recommendation is research |
| Compute Builder | Renamed Planner; produces a validated plan, does not execute | Enforces "validate before allocate" |
| Scheduler | Kept separate and above runtime | Placement policy must not depend on backend internals |
| CPU/GPU engines | Kept as `compute/cpu`, `compute/gpu`, created when their code exists | Avoids empty directories that suggest progress |

### 5.4 Central invariants

1. Every logical device references one physical device, and its memory quota
   fits in the uncommitted capacity. Memory is never oversubscribed.
2. Compute fractions sum to at most 1.0, except for `shared_time_sliced`
   devices, where overlap is the declared semantics.
3. A requested isolation level must be covered by the device's discovered
   maximum. Otherwise the request is rejected with `not_supported`.
4. Every report carries explicit non-claims (no synthetic capacity, no RAM as
   VRAM, no simulated-as-measured).
5. A capability marked `implemented` names a reproducible test.

---

## 6. Technology choices and justification

Full detail with sources: [technology-evaluation.md](technology-evaluation.md).

| Choice | Decision | Justification | Main alternative rejected |
| --- | --- | --- | --- |
| Language | C++23 | `std::expected`, `span`, `mdspan`, `to_chars`; broad toolchain support in 2026 | C++26 (reflection/contracts not yet portable) |
| Build | CMake 3.28+ presets, Ninja | Standard for C++ libraries; presets make CI and local builds identical | Bazel (toolchain burden) |
| Dependencies | None in core | Offline, auditable builds; no licensing surface | Bundled utility libraries |
| Vendor linkage | `dlopen` for discovery, optional link for execution | Builds and tests on hosts without SDKs; missing driver is a result, not a build error | Link CUDA/ROCm in core |
| Execution | Artifact-based (cubin/PTX/fatbin/SPIR-V/native) + library dispatch | Ships real execution without owning a compiler | Own IR/codegen (multi-year) |
| Compiler | None in v1; LLVM ORC/MLIR as Tier-3 candidate | Keeps scope on configuration and accounting | LLVM dependency now |
| Isolation model | Five-level ladder from vendor documentation | Makes guarantees explicit and rejectable | Best-effort sharing |
| Memory policy | In-house pools over vendor primitives (VMM, `cudaMallocAsync`) | Needed for exact accounting; VMA is Vulkan-only | Depend on VMA |
| Evidence | Test-enforced capability ledger | Prevents claims from outrunning code | README claims |

Verified technical facts used in these decisions (primary sources in §13):

- CUDA 13.x driver API enumeration and two allocation families (stream-ordered
  pools, virtual memory management).
- Vulkan 1.4 promotes `VK_KHR_cooperative_matrix` to core.
- HIP 7.0 introduced source/ABI-incompatible changes; `hipMallocManaged`
  requires `HSA_XNACK=1` and HMM support for system-allocated unified memory.
- SYCL 2020 defines host/device/shared USM; AdaptiveCpp implements it across
  CPU/NVIDIA/AMD with a single-pass LLVM JIT.
- TVM separates Relax (graph IR), a VM that orchestrates, and BYOC's four-stage
  partition/codegen/dispatch pipeline.
- IREE lowers through `flow` → `stream` → `hal`; `stream` is explicitly a
  scheduling and placement dialect.
- NVIDIA MIG provides memory protection, bandwidth QoS and error isolation;
  MPS provides SM-percentage and memory protection but no error isolation.
  MIG exposes at most 7 partitions; MPS supports up to 48 clients.
- C++26 completed technical work in March 2026 and is in the ISO approval
  process.
- LLVM ORC implements lazy compilation through lazy-reexports.

Assumptions explicitly not verified (listed in `docs/risks.md`): MIG SKU
availability, MPS interference behaviour, managed-memory failure timing,
`cuDeviceTotalMem_v2` versus usable memory, Vulkan compute performance parity,
and container/cgroup fidelity of `/proc` values.

---

## 7. Key design decisions and trade-offs

| ADR | Decision | Trade-off accepted |
| --- | --- | --- |
| [0001](adr/0001-language-and-build-baseline.md) | C++23, CMake, no core dependencies | Newer compiler floor; no C++26 reflection/senders yet |
| [0002](adr/0002-capability-honesty-model.md) | Two-axis capability model, test-enforced ledger | Every feature touches code, ledger and document |
| [0003](adr/0003-no-synthetic-capacity.md) | Logical devices are validated quotas; reject rather than degrade | Some user requests are impossible and must be refused clearly |
| [0004](adr/0004-compiler-strategy.md) | Artifact-based execution, no IR in v1 | No cross-op fusion or optimization; artifact validation is critical |

The unifying trade-off: **AvanT chooses auditability over apparent capability.**
It is slower to look impressive and faster to be trusted.

---

## 8. Hardest engineering challenges

| # | Challenge | Why it is hard | Current position |
| --- | --- | --- | --- |
| 1 | Portable execution without owning a compiler | PTX, fatbin, SPIR-V and native code have different ABIs, feature sets and failure modes | Tier 1/2 only; Tier 3 requires an ADR and evidence |
| 2 | Cross-vendor memory semantics | Managed memory, HMM/ATS, page migration and oversubscription behave differently and can fail at access time | Memory domains with `oversubscribable`/`page_faultable` flags; measured later |
| 3 | Isolation honesty | MIG is fixed-geometry; MPS bounds SMs but not bandwidth or errors; exclusive reservation depends on the environment | Five-level ladder; admission rejects unsupported levels |
| 4 | Accounting under failure | OOM, device loss, ECC errors and resets must not leave the ledger inconsistent | Lease/ownership model planned for M2; `resource_exhausted` already enforced |
| 5 | Measurement fidelity | Clock domains, async completion, timer overhead, throttling | Provenance field and dispersion required; no single-number claims |
| 6 | Multi-tenant security | Device memory reuse, side channels, container device exposure | No security claim below `physical_partition`; threat model required (Q7) |
| 7 | Distributed execution | Transport, topology, collective semantics, partial failure | Deferred to M5 with written questions before design |
| 8 | Driver/version matrix | CUDA 13.x, ROCm 7.x, Vulkan 1.4, ICDs, HIP ABI break | Stable entry points only; versions reported; no SDK link |

---

## 9. Initial repository structure

```text
AvanT-framework/
├── CMakeLists.txt              build entry point
├── CMakePresets.json           debug, release, asan, tsan
├── cmake/AvanTWarnings.cmake   warning and sanitizer policy
├── include/avant/              public headers
│   ├── version.hpp  error.hpp  capability.hpp  host.hpp
│   ├── device.hpp   backend.hpp  report.hpp  session.hpp
│   └── backends/{dynamic_library,probes}.hpp
├── core/src/                   version, error, capability, device types, report
├── compute/src/                device_catalog, host_probe
├── backends/src/               dynamic_library, cuda_probe, hip_probe,
│                               vulkan_probe, probes
├── runtime/src/                session
├── tools/avant_probe/          inventory CLI (text and JSON)
├── examples/                   host_report
├── tests/                      unit tests, harness, JSON schema check
├── docs/                       scope, architecture, terminology, principles,
│                               technology evaluation, capabilities, roadmap,
│                               milestone, build, testing, conventions,
│                               licensing, risks, ADRs, this report
├── .github/workflows/ci.yml    gcc/clang × debug/release, sanitizers, format
├── CONTRIBUTING.md
├── LICENSE                     Apache-2.0
└── README.md
```

Deliberately absent: `scheduler/`, `profiler/`, `planner/`, `memory/`,
`compute/cpu/`, `compute/gpu/`. They are designed in the architecture and
scheduled in the roadmap. Creating them empty would imply progress that has not
happened.

---

## 10. Verification evidence

Everything below was executed in the development container on 2026-12-05.

### Build

```text
cmake 4.5.1, ninja 1.13.2, g++ 14.2.0 (GCC)
-DAVANT_WARNINGS_AS_ERRORS=ON -DCMAKE_BUILD_TYPE=Debug
35 translation units, no warnings
```

### Tests

```text
17/17 tests passed (0.07 s)
Debug, warnings-as-errors: 17/17
Address+UB sanitizers:     17/17
```

The 17 cases cover: version, error model, capability invariants, documentation
sync, JSON escaping, text sections, quota overcommit rejection, isolation
requirements, host topology, host memory, partial-discovery notes, backend set,
CUDA absent path, HIP absent path, Vulkan presence-only contract, session
lifecycle, and end-to-end JSON schema validation.

### Real observation from the dev host

```text
AvanT 0.1.0 (foundation)
build      gcc 14.2.0, C++202302, Debug, rev ...
HOST
  cpu        AMD EPYC 9B14 (2 physical / 4 logical, 1 NUMA)
  isa        sse4_2 avx avx2 fma f16c avx512f avx512bw avx512_vnni avx512_bf16
  memory     15.6 GiB total / 13.5 GiB available, page 4096 B, 2 MiB huge pages 0
  discovery  implemented
BACKENDS
  host_cpu   available   discovery=implemented  execution=proposed  devices=1
  cuda       unavailable discovery=partial      execution=proposed  devices=0
  hip        unavailable discovery=partial      execution=proposed  devices=0
  vulkan     available   discovery=partial      execution=proposed  devices=0
             loader API 1.4.309; physical device enumeration is not implemented in M1
LOGICAL DEVICES
  none (no execution backend in this milestone)
```

Note the two honest outcomes: Vulkan is present but contributes no devices, and
every backend reports `execution=proposed`. The report cannot be misread as a
capability claim.

### What is not verified

- CUDA and HIP success paths: no such hardware in CI.
- Vulkan device enumeration: not implemented.
- Any performance number: none was measured, and none is claimed.

---

## 11. First milestone and acceptance criteria

M1 is split because discovery and execution carry different risks.

**M1a — verified inventory (complete).** Ten criteria, all checked in CI; see
[milestone-1.md](milestone-1.md#m1a-acceptance-criteria-met). Highlights: a
driverless host reports `unavailable` with zero devices; a detected device is
never reported as executable; overcommitted quotas and unsupported isolation
are rejected; every `implemented` capability names a test.

**M1b — CPU execution and first accounting (next).** Deliverables: CPU worker
pool with explicit worker count, host memory pools with hard limits, `OpGraph`
execution for CPU kernels, SAXPY and reduction examples, accounting and
determinism tests.

Exit criteria (abbreviated):

1. A CPU kernel runs on pool-allocated buffers and matches a reference result.
2. Total charge returns to zero after teardown; ASan/LSan clean.
3. A pool limit is hard: exceeding it returns `resource_exhausted`, no crash.
4. A plan needing more workers than its quota is rejected, not silently
   serialized.
5. Identical results across repeated runs and three worker counts.
6. Timings are labelled `host_timer` with dispersion over at least five
   repetitions.
7. No execution path allocates outside the pool.
8. The ledger moves `compute.cpu.execution` and `memory.pooling` to
   `implemented` with test evidence.

---

## 12. Risks, dependencies and unresolved questions

Full register: [risks.md](risks.md).

**Top risks**

1. Drifting into compiler work and never shipping execution (high/high) —
   mitigated by ADR-0004 and milestone gates.
2. Claiming a capability before it exists (medium/high) — mitigated by the
   test-enforced ledger.
3. No GPU hardware for verification, leaving GPU capabilities `partial`
   indefinitely (high/medium) — requires a scheduled hardware run before M3 can
   exit.
4. Managed memory failing late and breaking accounting (high/high) — mitigated
   by memory domains and measurement.
5. Overstating isolation as a security boundary (medium/high) — mitigated by
   the ladder and by refusing unsupported levels.

**Hard dependencies**

- C++23 toolchain, CMake 3.28+, Ninja: available.
- NVIDIA and AMD hardware for verification: **not available**.
- Compiler/artifact strategy: decided for v1, deferred for Tier 3.
- Legal review before distributing binaries that link vendor runtimes: not
  started.

**Unresolved questions**

| # | Question | Needed by |
| --- | --- | --- |
| Q1 | Is the canonical repository `AvanT` or `AvanT-framework`? | Before announcement |
| Q2 | Which workload is the first real target? | M3 planning |
| Q3 | Are Windows/macOS required before 1.0? | M2 planning |
| Q4 | Is distributed execution a 1.0 goal? | Before M2 |
| Q5 | Is a stable C ABI needed for third-party backends? | Before the second external backend |
| Q6 | Who owns published performance numbers? | Before M4 |
| Q7 | What is the threat model for untrusted kernels? | Before any multi-tenant claim |
| Q8 | Which config format and parser for the planner? | M4 |
| Q9 | When does AvanT adopt C++26? | M4 review |

---

## 13. Recommended next actions

1. **Decide the repository name (Q1)** and, if it is `AvanT`, rename
   `AvanT-framework` so redirects handle the old URL.
2. **Provision one NVIDIA and one AMD machine** for M3 verification, or accept
   that GPU capabilities stay `partial` and say so publicly.
3. **Start M1b** (CPU execution and accounting) — it needs no vendor hardware
   and produces the first real measurements.
4. **Write the threat model (Q7)** before any multi-tenant language enters the
   documentation.
5. **Record a hardware run** of `avant_probe --json` on CUDA and ROCm hosts and
   attach it to the milestone, so the success paths stop being unverified.
6. **Revisit the module boundaries** after M2, when the memory subsystem and
   scheduler exist and the layer diagram can be checked against real code.

---

## 14. Sources

Primary documentation used for the technical evaluation (December 2026):

- NVIDIA CUDA Toolkit 13.3 release notes —
  <https://docs.nvidia.com/cuda/archive/13.3.0/cuda-toolkit-release-notes/index.html>
- NVIDIA CUDA Programming Guide, stream-ordered memory allocator —
  <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/stream-ordered-memory-allocation.html>
- NVIDIA CUDA Programming Guide, compute fabric transport (VMM) —
  <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/compute-fabric-transport.html>
- NVIDIA Extended GPU Memory —
  <https://docs.nvidia.com/cuda/archive/13.2.0/cuda-c-programming-guide/egm.html>
- NVIDIA MIG user guide, concepts —
  <https://docs.nvidia.com/datacenter/tesla/mig-user-guide/latest/concepts.html>
- NVIDIA MIG user guide, MIG with MPS —
  <https://docs.nvidia.com/datacenter/tesla/mig-user-guide/latest/getting-started-with-mig.html>
- NVIDIA Multi-Process Service —
  <https://docs.nvidia.com/deploy/mps/index.html>
- Khronos Vulkan 1.4 feature proposal —
  <https://docs.vulkan.org/features/latest/features/proposals/VK_VERSION_1_4.html>
- Khronos Vulkan tutorial, cooperative matrices —
  <https://docs.vulkan.org/tutorial/latest/Advanced_Vulkan_Compute/09_Specialized_Math/01_introduction.html>
- AMD HIP unified memory management —
  <https://rocm.docs.amd.com/projects/HIP/en/latest/how-to/hip_runtime_api/memory_management/unified_memory.html>
- Khronos SYCL 2020 specification (revision 13) —
  <https://registry.khronos.org/SYCL/specs/sycl-2020/html/sycl-2020.html>
- AdaptiveCpp —
  <https://github.com/AdaptiveCpp/AdaptiveCpp>
- Apache TVM design and architecture —
  <https://tvm.apache.org/docs/arch/index.html>
- Apache TVM external library dispatch (BYOC) —
  <https://tvm.apache.org/docs/arch/external_library_dispatch.html>
- IREE Stream dialect —
  <https://iree.dev/reference/mlir-dialects/Stream>
- IREE HAL dialect —
  <https://iree.dev/reference/mlir-dialects/HAL>
- LLVM ORC design and implementation —
  <https://llvm.org/docs/ORCv2.html>
- ISO C++ trip reports (C++26 completion) —
  <https://herbsutter.com/category/c>
- CMake documentation —
  <https://cmake.org/cmake/help/latest/>
- AMD GPUOpen, Vulkan Memory Allocator —
  <https://gpuopen.com/vulkan-memory-allocator>
