# AvanT terminology

This document is normative for AvanT documentation and public contracts. The key words
**MUST**, **MUST NOT**, **SHOULD**, **SHOULD NOT** and **MAY** are used as described in
RFC 2119.

## 0. AHNR terms

### AHNR

**Artificial Hardware, Not Real.** Computational hardware created and managed
through software rather than additional physical hardware. AHNR is the mission of
AvanT.

### Artificial machine

An `avant.ahr/v1` configuration of artificial CPUs, RAM, software GPU, VRAM,
storage profiles, interconnects and queues. An artificial machine is not a
physical device and does not create capacity.

### Guest-visible capacity

The capacity an artificial machine presents to a guest or caller. It is reported
as `artificial` and may exceed backing capacity.

### Backing capacity

The measured host resources that actually support an artificial machine. It is
reported as `backed`. Backing capacity is always bounded by effective host
capacity.

### Unavailable capacity

Configured capacity with no backing. It is reported as `unavailable` and is
never silently allocated.

### Overcommit

An explicit policy that allows guest-visible capacity to exceed backing capacity
up to a declared ratio. Overcommit **MUST** be opt-in and **MUST** be visible in
every capacity report.

### Angius

A separate Rust project that owns the complete virtual-computer environment and
consumes AvanT through the C ABI. Angius is not part of AvanT.

## 1. Capability terms

### Physical device

A real CPU package, GPU, accelerator, memory domain or interconnect that an operating system
or driver reports. A physical device has a stable identity, measured capacity and provenance.

AvanT **MUST NOT** invent a physical device.

### Logical device

A schedulable view over physical capacity. Examples: a queue, a MIG instance, a partition, an
affinity group, or a device exposed through a supported virtualization mechanism.

A logical device **MUST** reference the physical capacity it draws from. A logical device
**MUST NOT** be presented as additional physical capacity.

### Virtualized device

A device presented through a supported virtualization mechanism such as a hypervisor, SR-IOV,
or vendor partitioning. It has a measured or contractually bounded capacity and a documented
isolation model.

AvanT **MUST NOT** treat an unmeasured virtualized device as free capacity.

### Simulated device

A model used for planning, testing or education. A simulated device has no physical execution
path and **MUST** be tagged `simulated`.

Simulated throughput, latency or capacity **MUST NOT** be reported as measured hardware
performance.

### Backend

A software adapter that can discover a device family and execute work on it. A backend may
wrap CUDA, HIP, Vulkan Compute, SYCL, a CPU runtime or another execution technology.

A backend **MUST** report unavailable capabilities explicitly. It **MUST NOT** silently emulate
a missing device and call the result physical execution.

## 2. Resource terms

### Resource pool

A named capacity domain, for example host RAM in bytes, device memory in bytes, logical CPU
cores, or compute queues.

A pool has total, reserved, committed and available capacity. Available capacity is a snapshot,
not a guarantee.

### Effective capacity

The capacity a process may actually use after affinity, cgroup, job-object or other applicable
limits. Effective capacity is distinct from physical host capacity and **MUST NOT** be reported
as the host's full capacity when a stricter limit applies.

### Process-local reservation

A reservation whose conflict domain is one operating-system process. It **MUST** be labelled
`process-local` and **MUST NOT** be described as machine-wide or distributed.

### Reservation

A lease over capacity for a workload. It has an owner, a scope, a start time, an expiry and a
release path.

A plan without a reservation is **advisory**. A reservation without a release path is invalid.

### Allocation

A concrete assignment of capacity from a reservation, such as a memory block, a device context
or a set of CPU cores.

An allocation **MUST** be traceable to a reservation and a resource pool.

### Workload

The unit of work to execute. A workload includes an artifact or entry point, resource
requirements, constraints, inputs and outputs.

A workload **MUST NOT** be assumed to run on every backend. Compatibility is a backend decision.

### Execution plan

A selected backend, device set, memory placement, constraints and warnings. A plan is a
decision, not evidence that execution occurred.

A feasible plan **MUST** state whether it is advisory or backed by a reservation.

### Measurement

A value observed from a real execution or probe, with hardware, software and method provenance.

### Estimate / simulation

A value derived from a model rather than measured execution. It **MUST** carry
`provenance = simulated` or `provenance = estimated`.

### Artificial compute fabric

A measured, versioned view of the logical compute and memory pools that a host can schedule,
together with their physical sources, available workloads, framework adapters and limitations.
The fabric is a contract, not a new computer.

### Artificial hardware definition

A versioned `avant.hardware/v1` document that declares logical or simulated pools. A CPU or
host-memory entry **MUST** name a measured parent and is bounded by that parent's effective
capacity. An accelerator or non-host memory entry **MUST** be tagged `simulated`, **MUST** remain
unavailable, and **MUST NOT** satisfy a physical request.

### Artificial device

A software-defined computational resource with an identifier, type, architecture, backend,
lifecycle state, logical configuration, physical mappings, available operations, memory domains,
limits and provenance. An artificial device **MUST** be backed by a real execution mechanism before
it is reported as executable. It **MUST NOT** be described as additional physical capacity.

### Artificial architecture definition

A versioned `avant.architecture/v1` document that declares processing units, memory spaces,
interconnects, execution queues and scheduling intent independently of a physical backend.
It **MUST NOT** be treated as an operational device until construction, capability validation
and execution validation succeed.

### Processing unit

A reusable logical unit inside a constructed device. A processing unit declares a kind,
count, worker threads, supported operations, dtypes, execution semantics and backend mapping.
A unit kind name alone **MUST NOT** imply a hardware capability; the declared operation and
dtype must map to an implemented backend.

### Constructed device

A device composed by the construction engine from processing units, memory spaces,
interconnects and queues. A constructed device has a compiled backend mapping, a lifecycle
state and an execution path. `configured` means validation succeeded; `available` is set only
after a successful execution.

### Constructed memory space

A logical memory space with a domain, limit, alignment, owner, locality and allocator. A
host-backed space may organize real host RAM; it **MUST NOT** fabricate capacity or imply
VRAM. Non-host domains remain unavailable until an allocator exists.

### Interconnect

A declared communication path between processing units and memory spaces. It records
topology, mechanism, synchronization, locality and optional measured bandwidth or latency.
An unmeasured transfer **MUST NOT** be modeled as instantaneous.

### Hardware profile

A versioned declarative description of desired CPU, memory, accelerator, operation and precision
requirements for a workload category. A profile **MUST NOT** promise unavailable hardware and
**MUST NOT** modify model weights or perform training itself.

### Hardware build result

A validated configuration produced by the builder. It is not a reservation and it **MUST NOT** be
reported as an execution.

### Logical AI pool

A named schedulable pool over physical capacity, for example `cpu-ai` over host CPU or a future
accelerator pool over a GPU backend. A logical pool **MUST** name its physical source. It
**MUST NOT** increase the capacity of that source.

### Artificial accelerator unit

A scheduling unit in a logical accelerator pool. It is not a physical GPU, a CUDA device, a
FLOP guarantee or a VRAM allocation. A backend **MUST** define what one unit means before the
unit is exposed. If no accelerator backend exists, the pool **MUST** report zero capacity and
`available: false`.

### Host-backed AI memory

A logical memory pool whose domain is `host_ram`. It **MUST** be labelled host-backed and
**MUST NOT** be presented as device VRAM.

### Planning decision

A durable `feasible` or `rejected` result produced from a resource request and a measured
snapshot. A planning decision is not a reservation, allocation or execution.

## 3. Memory terms

### Host RAM

Memory managed by the host operating system and accessible to host CPUs. Host RAM is not VRAM.

### Device memory

Memory attached to an accelerator and managed by its driver. Device memory is a separate domain
from host RAM.

### Unified memory

A backend-specific memory model in which data may migrate between host and device memory. It is
not a claim that device memory capacity has increased.

### Pinned / page-locked memory

Host memory locked for direct device access. It consumes host RAM and is a finite resource.

### Peer memory

Device memory accessible from another device through a supported interconnect. Peer access does
not merge the two devices' capacities into one pool unless the backend explicitly models it.

### Artificial computing architecture

A composed computational design for an AI workload: processing units, memory hierarchy,
interconnects, queues, scheduling policy, execution backend and provenance. It is not a claim
of new physical capacity and it is executable only when every required component maps to a
real backend or is explicitly rejected.

### Workload intent

A description of what an AI workload needs, such as operation, dtype, tensor shape, training
stage, latency target or data-locality hint. Intent is not a measurement. In the current
evolution prototype it is limited to a workload label and a matrix workload.

### Candidate architecture

An architecture generated for comparison. A candidate is constructed and executed only when
its composition validates. A candidate that fails validation remains in the report with its
rejection evidence; it is not silently removed.

### Architectural Evolution Engine

A measured design loop that analyzes a workload, generates candidate architectures, constructs
them, executes real workloads, compares results and selects a candidate. The current engine is
experimental and rule-based; it is not an autotuner or a model compiler.

### Artificial capacity claim

A statement about available compute, memory, interconnect or queue capacity. Every claim must
identify its domain, provenance (`measured`, `declared`, `simulated` or `unavailable`), scope,
amount, topology and lifetime. Aggregation must be topology-aware and must not double count
capacity that is already represented by another claim.

## 4. Capacity rules

1. A physical capacity report **MUST** identify the probe or source that produced it.
2. A logical or virtual device **MUST NOT** increase the sum of physical capacity for its domain.
3. Host RAM **MUST NOT** be reported as VRAM.
4. Simulated capacity **MUST NOT** satisfy a physical capacity request.
5. An unknown value **MUST** be reported as unknown, not as available.
6. A reservation **MUST** be released when execution ends, fails or is cancelled.
7. A backend **MUST NOT** be listed as available until a real probe and a real execution test
   have passed on that backend.
8. Effective capacity **MUST** be reported separately from physical host capacity.
9. A process-local reservation **MUST NOT** be advertised as machine-wide.
10. Aggregated artificial capacity **MUST NOT** exceed the sum of independently measured or
    explicitly declared capacity, and **MUST NOT** double count a parent resource.
11. A measured architectural comparison **MUST** retain the execution evidence, candidate
    rejection reasons and software-emulation labels.
12. A candidate selected by measured wall time **MUST NOT** be described as universally optimal.

## 5. Worked examples

### Example A: one GPU, two MIG instances

A physical GPU has 80 GiB of device memory. The platform creates two MIG instances with 40 GiB
each. AvanT may report two logical devices, but the total device-memory capacity remains 80 GiB.
It **MUST NOT** report 160 GiB.

### Example B: host RAM is not VRAM

A host has 128 GiB of RAM and a GPU with 24 GiB of VRAM. A workload requests 64 GiB of VRAM.
AvanT **MUST** reject the request or report that no compatible device has 64 GiB of device
memory. It **MUST NOT** satisfy the request with host RAM unless a specific unified-memory
backend and an explicit policy say so, and even then it **MUST** label the memory domain as
host-backed, not VRAM.

### Example C: simulation

A planning tool estimates that a model will take 12 ms on a hypothetical accelerator. The
result is a simulation. It **MUST NOT** appear in a benchmark table as measured latency.

### Example D: logical CPU set

A host has 32 logical cores. AvanT exposes a logical CPU set of 8 cores to a workload. The
physical capacity remains 32 cores; the logical set is a reservation and an affinity view, not
24 additional cores.
