# AvanT architecture

**Status:** the `core`, `hardware` (Linux effective CPU/memory), `memory` (host domain),
`scheduler` (operation/workload registry, request documents and advisory feasibility),
`fabric`, `device` (artificial device model, profiles and builder), `construction`
(`avant.architecture/v1` composition, registry and execution validation), `compute`
(tensors, workload graphs and CPU kernels), `evolution` (experimental candidate
construction and measured comparison) and `runtime` (CPU lifecycle, cancellation,
timeout and process-local reservations) slices exist. A real GPU backend,
profiler, daemon and distributed execution remain proposed or research work.

## 1. Design goals

- Keep physical capability, logical abstraction and execution separate.
- Make resource accounting explicit and inspectable.
- Allow backends to expose vendor-specific capabilities without contaminating the core.
- Keep the public contract small, versioned and language-neutral.
- Make the first implementation useful without pretending to be a complete runtime.

## 2. Module map

```mermaid
flowchart TD
    API["API / CLI / agent"] --> Builder
    API --> Construction
    API --> Evolution
    API --> Runtime
    API --> Profiler

    Builder --> Scheduler
    API --> Fabric
    API --> Device
    Construction --> Device
    Construction --> Runtime
    Construction --> Memory
    Construction --> Backends
    Evolution --> Construction
    Evolution --> Runtime
    Evolution --> Profiler
    Fabric --> Hardware
    Device --> Fabric
    Device --> Scheduler
    Runtime --> Scheduler
    Runtime --> Memory
    Runtime --> Backends
    Scheduler --> Hardware
    Memory --> Hardware
    Backends --> Hardware
    Backends --> Memory
    Profiler --> Runtime
    Profiler --> Hardware
    Evolution --> Core

    Hardware --> Core
    Memory --> Core
    Scheduler --> Core
    Backends --> Core
    Runtime --> Core
    Builder --> Core
    Device --> Core
    Profiler --> Core
```

Dependencies point downward. `core` depends on nothing in AvanT. Backends may depend on
vendor SDKs, but no vendor SDK is exposed through a public AvanT header.

| Module | Responsibility | Depends on | 0.3.0 status |
| --- | --- | --- | --- |
| `core` | Status, result, IDs, version, time, configuration primitives | Nothing | Implemented (subset) |
| `hardware` | Physical device model, discovery, topology, capabilities | `core` | Implemented for Linux, macOS and Windows CPU/RAM; peak RSS is Linux-only |
| `memory` | Address spaces, allocators, pools, transfers, accounting | `core`, `hardware` | Host allocator and accounting implemented; other domains unavailable |
| `fabric` | Logical AI pools, memory domains, framework adapters, measured provenance | `core`, `hardware` | Implemented as a measured report plus bounded `avant.hardware/v1` artificial-pool creation |
| `scheduler` | Requirement validation, operations, feasibility, placement, reservations | `core`, `hardware` | Operation/workload registry, request validation and advisory planner; process-local reservations live in runtime |
| `device` | Artificial device model, capabilities, profiles, builder | `core`, `hardware`, `fabric`, `scheduler` | CPU device report, profile registry and CPU-valid builder implemented; GPU device is unavailable |
| `construction` | `avant.architecture/v1` parsing, processing units, memory/interconnect composition, registry and execution validation | `core`, `device`, `memory`, `runtime`, `compute`, `backends` | CPU-backed devices and software GPUs implemented; physical GPU construction unavailable |
| `compute` | Typed tensors, operation catalog, workload graphs, CPU kernels and execution reports | `core`, `memory`, `runtime` | Implemented on CPU; no accelerator kernels |
| `evolution` | Workload analysis, candidate architecture generation, measured comparison, bottleneck report and recommendation | `core`, `construction`, `runtime`, `scheduler` | Experimental rule-based engine; real CPU measurements only |
| `runtime` | Sessions, execution lifecycle, cancellation, events | `core`, `hardware`, `memory`, `scheduler`, `backends` | CPU lifecycle, cancellation, timeout and process-local reservations implemented |
| `backends` | CPU, CUDA, Vulkan, HIP, SYCL execution adapters | `core`, `hardware`, `memory` | CPU matrix and CPU tensor-kernel backends implemented; CUDA/HIP/Vulkan/SYCL are unavailable interfaces |
| `profiler` | Metrics, traces, bottleneck analysis, recommendations | `core`, `runtime`, `hardware` | Process-local timing/RSS only; profiler proposed |
| `builder` | Declarative configuration, validation, plan composition | `core`, `hardware`, `scheduler`, `device`, `construction` | CPU-valid profile builds and architecture composition implemented; physical GPU construction unavailable |
| `api` / agent | Versioned external surface, CLI, local daemon | `runtime`, `builder` | CLI subset implemented |
| `python` | Official pybind11 extension over discovery, construction, compute, runtime and evolution | `fabric`, `construction`, `compute`, `runtime`, `evolution` | Implemented on Linux x86_64 for CPython 3.12/3.13; other wheels open |

### Why `hardware` and `backends` are separate

Discovery answers **what exists**. A backend answers **how to execute on it**. Merging them
would force every discovery path to link a vendor runtime and would make a capability report
impossible on a machine without the corresponding SDK.

### Why CPU/GPU engines are not top-level modules

CPU and GPU are backend families, not separate copies of the scheduler, memory engine and
runtime. They live under `backends/cpu`, `backends/cuda`, `backends/vulkan`, `backends/hip`
and `backends/sycl`. This keeps one resource model and one execution lifecycle.

### Why the profiler and distributed builder are postponed

A profiler without a runtime produces invented metrics. The CPU builder and construction engine
now have a working execution path, but a distributed builder without a topology and capacity
contract would encode assumptions that change as soon as remote execution is real. The profiler
and the distributed layer remain in the architecture; their first implementation follows
measured execution and an explicit topology contract.

## 3. Resource model

The model uses explicit provenance and ownership.

| Type | Meaning | Must not imply |
| --- | --- | --- |
| `PhysicalDevice` | A real CPU package, GPU, accelerator or other device reported by an OS/driver probe | That it is fully available to this workload |
| `LogicalDevice` | A schedulable view over physical capacity: queue, partition, MIG instance, affinity group | Additional physical capacity |
| `VirtualizedDevice` | A device provided through a supported virtualization mechanism | Unlimited or unmeasured capacity |
| `SimulatedDevice` | A model used for planning or testing | Real hardware performance |
| `ResourcePool` | Capacity in a domain (host RAM, device memory, cores, queues) | Free capacity without a snapshot |
| `Reservation` | A lease over capacity for a workload | Permanent ownership |
| `Allocation` | A concrete resource assignment made from a reservation | That the OS/driver will never fail a later operation |
| `Workload` | The thing to execute, with requirements and artifacts | That any backend can run it |
| `ArtificialDevice` | A software-defined device backed by measured capacity, with lifecycle, mappings and operations | Additional physical capacity |
| `HardwareProfile` | A versioned desired configuration for a workload category | A promise that unavailable hardware exists |
| `BuildResult` | A validated device/profile configuration | A reservation or execution |
| `ArchitectureSpec` | Declarative `avant.architecture/v1` composition of units, memory, interconnects and queues | An operational device |
| `CompiledDevice` | A validated software composition with backend mapping and lifecycle state | That execution succeeded |
| `ProcessingUnit` | A logical executable unit with operation/dtype/backend mapping | Additional physical cores |
| `ConstructedMemorySpace` | A host-backed space with a limit, owner and allocator | VRAM or fabricated capacity |
| `ExecutionPlan` | A selected backend, devices, memory placement and constraints | That the plan has executed |
| `Measurement` | A real observation with method and provenance | A guarantee for other hardware |

### 3.1 Accounting invariants

1. `sum(logical capacity) <= physical capacity` for a partition domain, unless the backend
   explicitly models oversubscription and reports it as such.
2. Host RAM and device memory are separate domains. A unified-memory backend may move data
   between them, but the plan must name the domain and the transfer policy.
3. A reservation has an owner, a scope and a release path. A plan without a reservation is
   advisory.
4. A simulated value has `provenance = simulated`; it is never placed in the same field as a
   measured value without a discriminator.
5. Every device has a stable identity from the OS/driver probe (UUID, PCI address, MIG UUID,
   or an explicitly documented fallback).
6. Unknown capability is `unknown`, not `available`.
7. A compiled device with `state=configured` is not operational; only a successful execution
   validation may move it to `available`.
8. A CPU-backed software GPU **MUST** report `software_emulation=true` and **MUST NOT** be
   described as physical GPU acceleration.
9. A construction request **MUST** be rejected when a requested processing unit, operation,
   dtype, backend, memory domain, interconnect or scheduling mode is not implemented.

### 3.2 Example: MIG

A MIG-capable GPU can be partitioned into isolated GPU instances. Each instance has a fraction
of memory and SM resources. AvanT may report each MIG instance as a logical device, but the sum
of all instances cannot exceed the physical GPU's measured capacity. A MIG instance is not a
second GPU.

## 4. Execution lifecycle

```mermaid
stateDiagram-v2
    [*] --> Validating
    Validating --> Rejected: invalid or infeasible
    Validating --> Planned: feasible
    Planned --> Reserving
    Reserving --> Starting
    Starting --> Running
    Running --> Completed
    Running --> Failed
    Running --> Cancelling
    Cancelling --> Cancelled
    Failed --> Recovering: retry policy
    Recovering --> Starting
    Completed --> [*]
    Cancelled --> [*]
    Rejected --> [*]
```

Rules:

- Validation and planning are side-effect free.
- Reserving is the first state that changes accounting.
- Starting may fail after a successful plan; that failure must release the reservation.
- Cancellation is cooperative for running work and immediate for queued work.
- A failed node/device is not silently replaced with an unmeasured device.
- Checkpoint and retry policy belong to the workload contract, not to an implicit guess.

## 5. Backend contract

A backend is responsible for:

- discovering its devices and capabilities;
- reporting memory domains and topology;
- validating that an artifact can run on a selected device;
- allocating and releasing device resources;
- compiling/loading or selecting an executable artifact;
- submitting work, synchronizing and cancelling;
- reporting measured events and errors;
- declaring unsupported features explicitly.

A backend is **not** responsible for identity, tenancy, billing, object storage, network policy
or platform credentials.

The common interface should be small. Vendor-specific features are exposed through a
capability extension mechanism rather than by adding every vendor concept to the core.

## 6. Memory engine

The memory engine owns:

- address-space and domain identity (`host`, `device`, `pinned`, `unified`, `peer`);
- allocators and pools with alignment and lifetime rules;
- accounting of reserved, committed and peak bytes;
- transfers and synchronization;
- fragmentation and OOM reporting.

It does not promise that host RAM can satisfy device-memory requirements. Unified memory is a
backend capability with its own migration and concurrency semantics, not a general replacement
for VRAM.

## 7. Scheduler

The scheduler answers:

1. Is the request internally valid?
2. Is the requested capacity available on a compatible device?
3. Which device/topology is the best fit under the stated constraints?
4. What must be reserved, and for how long?
5. What happens if the reservation cannot be honored?

The planner answers questions 1 and 2 for host CPU/RAM and validates the requested AI operation
against the executable operation registry. It is advisory and does not reserve. The fabric reports
logical pools over the same measured snapshot. The device module exposes logical devices, memory
domains and backend availability; the builder validates profile requirements against those
devices. The runtime revalidates and then acquires a process-local reservation lease before
execution. GPU placement, machine-wide leases and distributed placement are future work.

## 8. Public surface

The external surface should be versioned and minimal:

- `avant.capabilities/v1` — measured capabilities and limitations.
- `avant.fabric/v1` — measured physical capacity plus logical AI pools and memory domains.
- `avant.device/v1` — artificial devices, operations, memory domains and backends.
- `avant.profile/v1` — declarative hardware profiles.
- `avant.build/v1` — validated profile/device configuration.
- `avant.plan/v1` — request, operation and feasibility decision.
- `avant.execution/v1` — implemented CPU execution report with device/backend identity.
- A future C ABI for trusted native embedding.
- A future local daemon (UDS) for process-isolated integration.

JSON is the first external contract because it is inspectable, language-neutral and easy to
version. C++ headers are for native users; they are not a stable ABI.

## 9. Non-goals

- Creating physical capacity.
- Replacing a model compiler or training framework.
- Providing identity, tenancy, billing, storage or network isolation.
- Promising identical performance across vendors.
- Running untrusted workloads in the host process.
- Hiding resource limits behind automatic oversubscription.

## 10. Evolution rules

- Add a module only with an implementation, tests and a documented responsibility.
- Do not add a backend to the available list until it can discover and execute a test workload.
- Keep external schemas additive within a major version.
- Keep vendor headers out of public AvanT headers.
- Record architecture decisions in `docs/decisions/`.
