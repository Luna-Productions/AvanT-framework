# AvanT × ZipCloud integration architecture (historical, on hold)

> **Status: ON HOLD.** ZipCloud development is paused. This document is retained as a historical
> integration proposal. It does not define AvanT's mission, roadmap or 1.0 scope, and AvanT does
> not depend on ZipCloud. Active work follows
> [ADR 0006](decisions/0006-artificial-hardware-focus.md).

- **Recorded ZipCloud baseline:** 0.5.0 plus the 2026-12-05 AI-environment stage.
- **Recorded AvanT baseline:** 0.3.0 artificial compute fabric plus the construction engine
  (`avant.architecture/v1`, `avant.compiled/v1`, `avant hardware construct` / `execute`) and
  the experimental Architectural Evolution Engine (`avant.evolution/v1`, `avant evolve`).

## 1. Strategic relationship

AvanT and ZipCloud are separate products maintained by Neko AI.

- **AvanT** owns the compute abstraction and execution layer: capability discovery, resource
  modelling, planning, memory coordination, scheduling and backend execution.
- **ZipCloud** owns the cloud platform: identity, tenancy, infrastructure provisioning,
  provider integrations, storage, checkpoints, networking, workload lifecycle, usage and
  platform security.
- AvanT must remain usable without ZipCloud.
- ZipCloud must be able to use AvanT without making it the only compute technology.
- Neither product should be designed only around Neko AI's internal models.

The integration is a contract between two products, not a shared internal implementation.

## 2. What actually exists in ZipCloud today

The following was verified in the ZipCloud repository at `dbc516f`.

| Capability | Status | Evidence / limitation |
| --- | --- | --- |
| OIDC login (Microsoft, Google), JWT access tokens, rotating refresh tokens | **Implemented** | `control/src/Auth.cs`, `AuthEndpoints.cs` |
| Tenant scoping | **Partially implemented** | Single `ZIPCLOUD_TENANT_ID` scope; no RBAC |
| Provider provisioning (RunPod, Lambda, local stub) | **Implemented** | `control/src/Provider.cs` |
| Provider health and failover | **Implemented** | `ProviderRegistry`, `ProviderReconciler` |
| Durable allocations and jobs in SQLite | **Implemented** | `control/src/Store.cs` |
| Job execution / scheduler / node agent | **Implemented, opt-in CPU** | `JobExecutor` with `ZIPCLOUD_JOB_EXECUTION`; no node agent or GPU |
| Durable AI environments | **Implemented** | `EnvironmentService`, `ai_environments`, `env` CLI |
| Workload-aware AvanT plan | **Implemented** | `--workload`, `--framework`, `selected_backend` |
| Usage reporting | **Partially implemented** | Allocation-interval history for 14 days; no invoicing ledger |
| Dataset/checkpoint/object storage | **Not implemented** | No storage service in the control plane |
| Platform monitoring | **Partially implemented** | Provider health only |
| Network/tenant isolation | **Not implemented** | No network-layer isolation; single tenant scope |
| RBAC, audit log, secret manager | **Not implemented** | Documented as open in ZipCloud architecture |
| Web and native clients | **Implemented** | Angular console, React widgets, Avalonia desktop/Android |

Consequences:

1. ZipCloud provisions machines and, with the opt-in executor, runs the bounded AvanT CPU
   workload. It does not yet schedule arbitrary or GPU workloads.
2. There is no artifact, dataset or checkpoint service for AvanT to consume.
3. A production integration must add workload lifecycle, storage references, isolation and
   telemetry ingestion to ZipCloud.
4. AvanT must not absorb those platform responsibilities to compensate.

## 3. What actually exists in AvanT today

| Capability | Status |
| --- | --- |
| Linux host/effective CPU and memory discovery | **Implemented** |
| cgroups v1/v2, affinity and fractional CPU quotas | **Implemented on Linux** |
| Capability JSON report | **Implemented** |
| Workload/framework registry and effective-capacity plan | **Implemented, advisory only** |
| CPU matrix-multiplication runtime | **Implemented** |
| Cooperative cancellation and timeout | **Implemented** |
| Process-local CPU/RAM reservations | **Implemented; not machine-wide** |
| Host-memory engine | **Implemented for host RAM** |
| Logical AI fabric (`avant.fabric/v1`) | **Implemented, read-only** |
| Artificial device model (`avant.device/v1`) | **Implemented for CPU; GPU unavailable** |
| AI operation registry | **Implemented; matmul executable, other kernels proposed** |
| Hardware profiles and builder (`avant.profile/v1`, `avant.build/v1`) | **Implemented for CPU-valid profiles** |
| Artificial hardware construction (`avant.architecture/v1`, `avant.compiled/v1`) | **Implemented for CPU-backed devices and software GPUs** |
| Architectural evolution (`avant.evolution/v1`, `avant evolve`) | **Experimental; rule-based candidates and real local measurements** |
| Multi-node artificial capacity and topology | **Planned; not implemented** |
| Physical GPU discovery or execution | **Not implemented** |
| Pinned, device, unified and peer memory | **Not implemented** |
| Distributed execution | **Not implemented** |
| Profiler, C ABI, daemon, distributed execution | **Not implemented** |

The integration can read measured fabric and plan decisions and execute a bounded CPU workload
through the CLI. ZipCloud's opt-in `AvanTRunner`/`JobExecutor` path and its
`AvanTComputeProbe`/`ComputePlanner` planning path have been verified against a real AvanT
binary. It cannot execute GPU workloads, reserve capacity across processes, or provide device
telemetry. Cancellation and timeout exist inside one AvanT process; ZipCloud's process adapter
can terminate a child process, but that is not an AvanT reservation lease.

## 4. Responsibility matrix

`A` = accountable, `R` = responsible, `C` = consulted, `I` = informed.

| Concern | AvanT | ZipCloud | Boundary |
| --- | --- | --- | --- |
| User identity and authentication | I | **A/R** | AvanT never authenticates cloud users |
| Tenant and quota policy | C | **A/R** | AvanT enforces limits it is given |
| Infrastructure provisioning | I | **A/R** | ZipCloud selects and rents the machine |
| Provider credentials | I | **A/R** | AvanT never receives cloud provider credentials |
| Physical compute discovery | **R** for compute devices | **R** for cloud inventory | ZipCloud passes inventory; AvanT verifies locally |
| Compute capability report | **A/R** | C | Versioned report |
| Workload requirement collection | C | **A/R** | ZipCloud owns the user-facing request |
| Feasibility and compute plan | **A/R** | C | AvanT returns a plan or rejection |
| Resource reservation | **R** inside the node | **A** for cloud capacity | Two-level reservation |
| Memory allocation and transfers | **A/R** | I | AvanT owns device/host memory |
| Workload execution | **A/R** | C | ZipCloud monitors, does not reimplement |
| Job lifecycle and cancellation | C | **A/R** | ZipCloud owns the platform job state |
| Artifact and checkpoint storage | I | **A/R** | AvanT consumes opaque references |
| Dataset storage | I | **A/R** | ZipCloud |
| Usage, billing and quotas | C | **A/R** | AvanT emits metrics; ZipCloud bills |
| Platform monitoring | I | **A/R** | ZipCloud |
| Workload telemetry | **A/R** | C | AvanT emits; ZipCloud stores/displays |
| Tenant/network isolation | C | **A/R** | Platform responsibility |
| Process/device isolation | **A/R** | C | AvanT process boundary plus OS controls |
| Public API surface | **A/R** for AvanT API | **A/R** for ZipCloud API | No internal leakage |
| Distributed placement | **R** research | C | Not in v1 |

## 5. Integration diagram

```mermaid
flowchart TD
    U["User / AI project"] --> ZAPI["ZipCloud API"]
    ZAPI --> ZWM["ZipCloud workload manager"]
    ZWM --> ZDB[("ZipCloud state\njobs, quotas, usage")]
    ZWM --> ZST[("ZipCloud storage\nartifacts, datasets, checkpoints")]
    ZWM --> ZIL["ZipCloud AvanT integration layer"]
    ZIL -->|"capability request"| AG["AvanT agent in allocation"]
    AG --> CAP["AvanT capability report"]
    ZIL -->|"execution request"| AG
    AG --> PLAN["AvanT planner"]
    PLAN --> RT["AvanT CPU runtime"]
    RT --> CPU["CPU backend"]
    RT --> GPU["GPU backend (future)"]
    CPU --> HW["Physical CPU / host RAM"]
    GPU --> GHW["Physical GPU / device memory"]
    AG -->|"plan, status, metrics"| ZIL
    ZIL --> ZWM
```

The **ZipCloud AvanT integration layer** is a ZipCloud-side adapter. It translates ZipCloud
workload records into AvanT contracts and translates AvanT status back into ZipCloud state.
It is not part of AvanT.

## 6. Integration boundary options

| Option | Latency | Isolation | Portability | Operational cost | Verdict |
| --- | --- | --- | --- | --- | --- |
| In-process C ABI (P/Invoke from C#) | Lowest | Lowest | Medium | Low | **Only for trusted native hosts** |
| Native C++ library linked into ZipCloud | Lowest | Lowest | Low | Medium | **Rejected** for the control plane |
| Local CLI/agent process per allocation | Low | High | High | Low | **Recommended first** |
| Long-lived local daemon over UDS | Low | High | High | Medium | **Recommended second** |
| Network service | Medium | High | High | High | **Deferred** to distributed phase |

### Decision

1. **First integration:** ZipCloud launches a short-lived AvanT agent inside the allocated
   machine. The agent reads a versioned JSON request, emits a capability report or plan, and
   exits. No network listener, no C#/C++ ABI.
2. **Second integration:** a local `avantd` daemon over a Unix domain socket for multi-job
   execution, cancellation and telemetry. The daemon is opt-in and local-only by default.
3. **C ABI:** reserved for trusted native applications that need in-process calls. It must
   expose opaque handles, versioned structs and error codes, not C++ types.
4. **Network service:** only when distributed execution and a concrete transport are in scope.

Why not P/Invoke directly from the ZipCloud control plane:

- C++ ABI and standard-library coupling across compilers.
- A crash or memory corruption in a compute library would take down the control plane.
- Multi-tenant untrusted workloads require process/OS isolation.
- The control plane is C#; a process contract is easier to version and test.

## 7. API and interface contracts

The full sketches are in [api-contracts.md](api-contracts.md). The integration uses:

- `avant.capabilities/v1` — measured capability report.
- `avant.plan/v1` — workload, framework and resource request plus feasibility decision and
  selected backend.
- `avant.request/v1` — implemented versioned planning request document.
- `avant.execution/v1` — implemented CPU report with additive lifecycle, reservation, memory and
  device/backend identity fields. Cancellation and timeout are implemented in-process; distributed
  cancellation is not.
- `avant.device/v1` — implemented artificial device, memory-domain and backend report.
- `avant.profile/v1` — implemented declarative hardware profiles.
- `avant.build/v1` — implemented CPU-valid profile/device configuration result.
- A future C ABI with `avant_client_*` opaque handles.

Contract rules:

- Every payload has a `schema` string.
- Unknown JSON fields are ignored by the receiver for forward compatibility.
- Missing required fields fail closed.
- Capability negotiation happens before execution.
- AvanT never receives provider credentials or tenant secrets.
- Artifact and checkpoint URIs are opaque references owned by ZipCloud.

## 8. Resource allocation and execution workflow

### 8.1 Environment and planning workflow (implemented)

1. ZipCloud creates or selects an allocation and provisions a machine.
2. ZipCloud starts the AvanT agent with a capability request.
3. AvanT probes the local machine and returns `avant.fabric/v1` and optionally
   `avant.device/v1`.
4. ZipCloud submits workload and framework identity plus the available inventory.
5. AvanT returns `avant.plan/v1` with `feasible`, selected device, selected backend, reasons and
   warnings.
6. ZipCloud persists the decision as a compute plan and, when requested, as a durable AI
   environment. An environment-linked training job is executed through `avant run` and stores an
   `avant.execution/v1` report.
6. ZipCloud records the decision in `compute_plans` and returns it to the dashboard.
7. No execution occurs; the plan is advisory.

### 8.2 Execution workflow (after AvanT runtime and ZipCloud storage exist)

1. User creates an environment and submits a workload.
2. ZipCloud resolves artifacts, datasets and checkpoints to opaque URIs.
3. ZipCloud provisions or selects infrastructure.
4. ZipCloud sends the execution request and inventory to AvanT.
5. AvanT validates the artifact/backend compatibility and returns a plan.
6. ZipCloud approves the plan and creates a job record.
7. AvanT reserves local resources and starts execution.
8. AvanT streams status and measured metrics; ZipCloud persists them.
9. On completion, AvanT reports outputs and releases reservations.
10. ZipCloud persists results/checkpoints and settles usage.

### 8.3 Failure handling

| Failure | Required behavior |
| --- | --- |
| Request cannot be satisfied | Return infeasible with reasons; never invent capacity |
| Provider cannot provision | ZipCloud tries another provider or fails the job |
| GPU unavailable after plan | AvanT fails closed; no silent CPU substitution |
| Device lost / driver reset | Mark execution failed; release reservation; retry per policy |
| OOM | Report domain and requested/available bytes; do not swap VRAM for RAM |
| Process crash | ZipCloud detects agent exit; releases platform allocation; cleans orphans |
| Node loss | ZipCloud reschedules from checkpoint if the workload supports it |
| Cancellation | AvanT stops work cooperatively; ZipCloud records cancelled |
| Duplicate request | Idempotency key prevents double execution |
| Timeout | Lease expiry and explicit cleanup; no orphaned reservations |

## 9. Security and isolation assessment

### 9.1 Ownership

ZipCloud remains responsible for platform security: authentication, authorization, tenant
boundaries, network policy, storage access, secrets and audit. AvanT is responsible for the
compute process and the resources it is explicitly granted.

### 9.2 Required controls

- Run the AvanT agent as a dedicated unprivileged user, not root.
- Grant only the device nodes and files required by the plan.
- Use cgroups/Job Objects for CPU and memory limits where available.
- Use containers, namespaces, seccomp/AppArmor/SELinux or a VM for untrusted workloads.
- Do not pass provider credentials to AvanT.
- Pass secrets through files or file descriptors, never logs or command lines.
- Verify artifact digests before execution.
- Make the local daemon UDS-only by default; no TCP listener without explicit configuration.
- Emit an audit record for plan, start, cancel, failure and cleanup.
- Enforce resource limits independently of workload cooperation.

### 9.3 Gaps that block production integration

- ZipCloud has no RBAC, network-layer tenant isolation, object storage or audit log yet.
- AvanT has no runtime, isolation implementation or telemetry pipeline yet.
- There is no artifact signing or digest verification in either product.
- There is no tested multi-tenant execution path.

These gaps mean the integration is **not production-ready** even after the planning handshake
works. They must be closed before claiming secure multi-tenant execution.

## 10. Performance risk assessment

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Process startup per job | Latency for short jobs | Batch or use a daemon after the CLI path is proven |
| JSON/UDS overhead | Small relative to model work; large for micro-kernels | Measure; use binary framing only if needed |
| Host↔device copies | Dominant cost for many workloads | Pinned memory, async transfers, layout planning |
| Memory fragmentation | OOM despite free bytes | Pools, alignment rules, accounting |
| Scheduling overhead | Underutilization | Topology-aware placement, batching |
| Multi-GPU communication | Scaling loss | Measure interconnect; do not assume linear scaling |
| Distributed overhead | Worse than single node | Defer until measured |
| Checkpoint/dataset I/O | Long stalls | ZipCloud storage integration, async prefetch |
| Agent/control-plane polling | Wasted CPU | Event stream or long-poll after daemon phase |
| Unmeasured performance claims | Loss of trust | Require reproducible benchmarks and provenance |

No performance claim is valid without:

- exact hardware and driver versions;
- software and artifact versions;
- warm-up and measurement method;
- sample size and variance;
- comparison baseline;
- whether the result is measured or simulated.

## 11. Compatibility and versioning

- AvanT uses semantic versions for the binary and schema versions for contracts.
- `avant.capabilities/v1` and `avant.plan/v1` are stable within major version 1.
- `avant.execution/v1` is implemented for the built-in CPU workload and is additive within v1.
  New `state`, `termination_reason`, `reservation` and `memory` fields do not change existing
  meanings.
- `avant.capabilities/v1` adds effective CPU/memory fields while preserving host capacity fields.
- `avant.fabric/v1` adds `effective_units`, memory-domain pools and `reservation_scope` while
  preserving existing pool fields.
- Additive fields are allowed within a major version; receivers ignore unknown fields.
- Removing or changing the meaning of a field requires a major version.
- Capability negotiation reports supported schemas, backends and features.
- ZipCloud should pin a compatible AvanT range, not a commit hash.
- No silent downgrade: if a required capability is missing, fail closed.
- The C ABI, when introduced, has its own `abi_version` and `struct_size` fields.

## 12. Incremental implementation roadmap

| Phase | Deliverable | Acceptance |
| --- | --- | --- |
| 0 | Foundation docs and capability core | Current repository: build, tests, honest report |
| 1 | AvanT CPU execution runtime | **Implemented:** CPU matrix workload, lifecycle, cancellation, timeout and process-local reservations; artifact loader open |
| 2 | Planning-only ZipCloud handshake | **Implemented:** fabric, plan, durable decision and Compute page |
| 3 | First GPU backend (CUDA proposed) | Real GPU discovery and a tested kernel; no MIG capacity inflation |
| 4 | ZipCloud execution integration | **CPU path opt-in:** job runs inside a local allocation and the report persists; GPU, metrics and checkpoints open |
| 5 | Memory engine and profiler | Host engine implemented; pinned/device/unified/peer domains and profiler open |
| 6 | Builder and declarative plans | Versioned config compiles to a plan |
| 7 | Distributed execution | Only after single-node runtime and transport are proven |

Phase 2 is intentionally before Phase 3: it validates the contract without pretending that
GPU execution exists.

## 13. Decisions requiring approval

1. **Integration boundary:** approve the CLI/agent-first process boundary and defer P/Invoke.
2. **First GPU backend:** approve CUDA first, or require Vulkan/HIP first for portability.
3. **Artifact model:** decide whether AvanT consumes precompiled artifacts, source, or both.
4. **Storage ownership:** confirm ZipCloud owns datasets, artifacts and checkpoints; AvanT
   receives opaque references only.
5. **Isolation model:** choose container/VM/process baseline for untrusted workloads.
6. **Telemetry contract:** approve the metric names, units, provenance and retention.
7. **v1 scope:** confirm single-node execution before distributed.
8. **Version policy:** approve schema major-version and deprecation rules.
9. **GPU partitioning:** decide whether MIG/vGPU is in v1 or later.
10. **Windows/macOS support:** decide whether v1 is Linux-only.

## 14. Unresolved questions

- Which workload classes are first: training, fine-tuning, inference, build/render, or custom?
- What artifact format and ABI will AvanT execute first?
- Does ZipCloud expose a stable artifact digest and checkpoint API before AvanT execution?
- Which GPU vendor and driver matrix is the reference for performance claims?
- How are multi-tenant quotas enforced across ZipCloud and AvanT?
- What is the checkpoint consistency model on node loss?
- Is a local daemon acceptable operationally, or must the agent remain short-lived?
- Which isolation technology is available on the target providers?
- How will AvanT be packaged and updated inside long-lived allocations?
- What is the support policy for older AvanT schemas in ZipCloud?

## 15. Core principle

> AvanT manages and optimizes computation. ZipCloud provides and operates the AI cloud
> infrastructure that makes that computation available to users.

Neither product should absorb the other's responsibilities. The contract between them should
be small, versioned and independently testable.
