# Architecture

This document describes the target architecture, what exists today, and the
rules that keep the two from drifting apart. It is a working design, not a
finished specification: modules are added when the first code that belongs in
them exists, and every module boundary below has a stated reason.

## 1. Constraints that shape the design

1. **No invented hardware.** AvanT cannot create CPUs, GPUs, RAM or VRAM. Every
   abstraction must resolve to a physical device that was discovered, or be
   reported as unavailable.
2. **No link-time vendor SDK dependency.** A build must succeed on a machine
   with no CUDA, ROCm or Vulkan SDK. Vendor drivers are opened at runtime, and
   a missing driver is a reported condition, not a build failure.
3. **No silent degradation.** If a workload requires isolation the device
   cannot provide, the request is rejected. AvanT does not quietly substitute
   weaker guarantees.
4. **Accounting before convenience.** Every byte and every unit of compute that
   AvanT hands out is charged to a physical device. There is no untracked path.
5. **Portable core, vendor-specific edges.** Vendor headers and types never
   cross a module boundary. Backends translate.

## 2. Layers and dependency direction

```text
                 +--------------------------------------+
  L5  planning   |  planner/ (compute builder)          |
      & insight  |  profiler/ (telemetry, advisor)      |
                 +------------------+-------------------+
                                    |
                 +------------------v-------------------+
  L4  placement  |  scheduler/                          |
                 +------------------+-------------------+
                                    |
                 +------------------v-------------------+
  L3  runtime    |  runtime/  (session, execution)       |
                 +------------------+-------------------+
                                    |
                 +------------------v-------------------+
  L2  drivers    |  backends/ (vendor discovery + adapters)
                 +------------------+-------------------+
                                    |
                 +------------------v-------------------+
  L1  resources  |  compute/ (device model, catalog)     |
                 |  memory/  (domains, pools, transfers) |
                 +------------------+-------------------+
                                    |
                 +------------------v-------------------+
  L0  base       |  core/ (types, errors, ledger, report)|
                 +--------------------------------------+
```

Rules:

- A module may include headers from lower layers only. `core` includes nothing
  from AvanT except its own headers.
- `backends` may not include `runtime`; a backend does not know what a session
  is.
- `scheduler` may not include any vendor header or any concrete backend header.
  It reasons over `PhysicalDevice`, `LogicalDevice`, `DeviceQuota` and backend
  manifests.
- `profiler` observes; it never mutates execution state.
- `planner` validates and produces plans; it never allocates or launches. The
  separation is what makes "validate before allocate" enforceable.

Today only L0, L1 (compute part), L2 (discovery part) and L3 (session) exist.

## 3. Module responsibilities

| Module | Owns | Must not |
| --- | --- | --- |
| `core` | version, `Error`/`Result`, capability ledger, report serialization, device value types | know about drivers, sessions or scheduling |
| `compute` | physical/logical device model, quota validation, host probe | allocate device memory, launch work |
| `memory` (M2/M3) | memory domains, pools, transfers, per-device accounting | choose where a workload runs |
| `backends` | vendor discovery, capability manifests, device contexts, artifact loading | schedule across devices, own session state |
| `runtime` | session lifecycle, plan execution, event emission | encode vendor details or placement policy |
| `scheduler` | admission control, placement, queueing policy | touch driver APIs directly |
| `profiler` | measurements with provenance, event collection, reports | present modelled values as measured |
| `planner` | declarative config validation, `ComputePlan` construction | allocate, launch, or assume capacity |

## 4. Core data model

### 4.1 Physical and logical devices

`PhysicalDevice` is discovered, never invented: backend, index, kind, name,
memory capacity, driver version, compute capability where the platform exposes
it, and `max_isolation` — the strongest guarantee the platform actually offers
for that device.

`LogicalDevice` is a *view* over exactly one physical device:

```text
LogicalDevice = { name, backend, physical_index, quota{memory_bytes, compute_fraction}, isolation }
```

The catalog enforces, in code and in tests:

- the physical device exists;
- the name is unique;
- memory is never oversubscribed — committed bytes plus the new quota must fit;
- compute fractions must sum to at most 1.0, except for `shared_time_sliced`
  devices, where overlapping in time is the stated semantics;
- the requested isolation must be covered by the device's `max_isolation`.

This is the executable form of the project's central claim: a logical device
adds a *share*, never capacity.

### 4.2 Isolation ladder

| Level | Guarantee | Typical mechanism |
| --- | --- | --- |
| `none` | Only API-level memory safety | independent contexts, no partitioning |
| `shared_time_sliced` | Concurrent execution, no latency bound | CUDA streams, MPS without SM limits, Vulkan queues |
| `shared_sm_percentage` | Bounded share of SMs, still no error isolation | MPS active-thread percentage |
| `physical_partition` | Dedicated SMs and memory slices, error isolation | MIG GPU instances, vendor partition modes |
| `exclusive` | Whole device reserved for one workload | device reservation enforced outside AvanT |

The ladder describes interference guarantees, not security. NVIDIA documents
that MIG provides memory protection, bandwidth QoS and error isolation, while
MPS does not provide error isolation. AvanT therefore never reports MPS as
`physical_partition`, and never reports a shared device as `exclusive`.

### 4.3 Memory domains

A pointer alone is not enough to reason about memory. Every allocation in AvanT
carries a domain:

| Field | Why it matters |
| --- | --- |
| `kind` | host pageable, host pinned, device local, device managed, coherent system, remote fabric |
| `addressable_by_host` / `addressable_by_device` | determines whether a copy is required |
| `migratable`, `page_faultable` | managed memory may move or fault on access |
| `oversubscribable` | managed memory can be over-committed, then fail at access time — AvanT must not treat it as free capacity |
| `zero_initialized` | claimed only when the platform documents it for that path |
| `charged_to` | the physical device pool that owns the bytes |

Accounting invariants:

1. Every allocated byte is charged to exactly one pool (host or one device).
2. `sum(charged) <= capacity` for hard pools; oversubscribable domains are
   reported as `soft` and never counted as guaranteed capacity.
3. Ownership never moves implicitly. A transfer copies; it does not reassign
   the charge.
4. Session teardown releases all leases; any lease still live is reported.

## 5. Execution model

AvanT does not compile kernels in 0.1.0 or in the first execution milestones.
It schedules and validates work that is already in a form a backend can load.

Three integration tiers, in order of implementation:

**Tier 1 — library dispatch (M2/M3).** A node calls a vendor or portable
library (BLAS, DNN, oneDNN) with explicit buffers. This is real execution with
real accounting, and it is where most AI workloads spend their time.

**Tier 2 — precompiled artifacts (M3).** A node references a kernel artifact:

```text
KernelArtifact = { backend, format, entry_point, target_arch, arg_schema, required_features }
```

Formats are backend-defined: cubin/PTX for CUDA, fatbin/code object for HIP,
SPIR-V for Vulkan, a native function pointer for CPU. AvanT validates that the
artifact matches the device (architecture, features, argument layout) before
launch. Compilation happens outside AvanT.

**Tier 3 — compiler integration (research).** TVM, IREE or an MLIR/LLVM based
pipeline emits artifacts that AvanT consumes, or AvanT grows its own codegen.
This is deliberately *not* designed yet. Owning an IR and a compiler is a
multi-year effort and would dominate the project; the honest position is to
integrate first and build only if integration proves insufficient.

An execution unit is an `OpGraph`: a DAG of kernel launches, library calls,
copies, memsets and barriers over explicitly owned buffers, with explicit
dependencies. There are no implicit synchronizations and no implicit copies.

## 6. Backend contract

A backend declares, rather than implies, what it can do:

```text
BackendManifest = {
  backend id, runtime library, version,
  supported artifact formats,
  memory domains and their properties,
  isolation levels offered per device,
  supported operations and data types,
  limitations (e.g. "no cooperative launch on this arch")
}
```

Discovery (implemented) and execution (proposed) are separate interfaces, so a
backend can ship discovery without pretending it can execute. That is exactly
what `backends/` does today: it enumerates, and reports
`execution = proposed`.

## 7. Scheduling model

The scheduler consumes a `ComputePlan` and the device catalog:

- **Admission:** reject plans whose memory, compute fraction, or isolation
  requirement cannot be met. Rejection is a first-class result, not a fallback.
- **Placement v0 (M2):** best-fit over eligible logical devices, honoring
  affinity and backend constraints, FIFO within priority class.
- **No preemption, no migration, no latency SLOs in v1.** Those require
  mechanisms the platforms do not uniformly provide, and claiming them would be
  a false capability.

## 8. Profiler model

Measurements carry provenance:

```text
Measurement = { name, value, unit, source, device, clock_domain, start, end, repetitions, dispersion }
```

`source` is one of `host_timer`, `device_timer`, `hardware_counter`,
`driver_query`, `model`, `simulation`. Rules:

- Modeled and simulated values are labelled and never mixed into an aggregate
  with measured values.
- Cross-device comparisons require a stated calibration; otherwise they are
  reported as separate measurements.
- A recommendation is only as good as the model behind it. That is why
  `profiler.recommendation` is `research`, not `proposed`.

## 9. Compute Builder becomes the Planner

The original proposal listed a "Compute Builder" for declarative construction
of configurations. Split into two pieces:

1. **Planner** — takes a declarative description (builder API now, external
   config later), validates it against the catalog, and produces a
   `ComputePlan`. It performs no allocation and no launch.
2. **Runtime** — executes a validated plan.

A single object that both decides and executes would hide exactly the
information a user needs to audit resource use.

## 10. Threading and lifetime

- No global mutable state. A `Session` owns the inventory and the backend
  handles for its lifetime.
- Public entry points are thread-safe by locking; execution is asynchronous by
  design, but 0.1.0 exposes no execution API.
- Backend handles outlive logical devices; logical devices never outlive the
  physical device they reference.
- Errors are values (`Result<T>`), not exceptions. Exceptions are caught at the
  session boundary and converted, because vendor libraries still throw.

## 11. Decisions relative to the proposed module list

| Proposed area | Decision | Reason |
| --- | --- | --- |
| Core | kept | Already the dependency root; no vendor knowledge |
| Runtime | kept, narrowed | Session and execution only; scheduling stays out |
| Compute | kept | Device model is the natural home for capacity semantics |
| CPU Engine | kept as `compute/cpu` in M2 | Becomes real when the thread pool exists |
| GPU Engine | kept as `compute/gpu` in M3 | Device management per vendor, not per API |
| Memory Engine | kept, renamed Memory Subsystem, own `memory/` | Used by CPU, GPU and scheduler; not a sub-detail of compute |
| Scheduler | kept, separate | Placement policy must not depend on backend internals |
| Backend System | kept | Discovery now, execution adapters later |
| Model Profiler | split into telemetry and advisor | Measurement is engineering; recommendation is research |
| Compute Builder | renamed Planner, produces validated plans | Enforce "validate before allocate" |
| — | added capability ledger | Prevents claims from outrunning code |

## 12. How the tree grows

| Milestone | New directories | Why then |
| --- | --- | --- |
| M1b | `compute/cpu/`, `memory/` | First real execution and first accounting |
| M2 | `scheduler/` | Placement needs more than one executable resource |
| M3 | `compute/gpu/`, `backends/cuda/` | First artifact launch path |
| M4 | `profiler/`, `planner/` | Measurement and declarative configuration |
| M5+ | `distributed/` | Only after single-node behaviour is measured and stable |

## 13. Non-goals for the architecture

- A virtual machine monitor or hypervisor.
- A general-purpose tensor compiler.
- A cluster orchestrator that replaces Slurm or Kubernetes; AvanT should be
  usable *under* them.
- A cross-vendor performance portability claim. Portability of the API is a
  goal; identical performance is not a claim AvanT can make.
