# Artificial computing architecture

> **Historical note (0.4.0):** the `avant` command-line product was removed.
> Command examples in this document describe the historical implementation and
> are retained as a record. Current interfaces are the C++ library, the
> versioned C ABI and the Python, TypeScript, Rust and C# bindings.


**Status:** target architecture. The construction engine, the CPU tensor compute engine and
the operation-level `avant.workload/v1` graph are implemented for CPU-backed devices; the
Architectural Evolution Engine is experimental. Distributed artificial capacity, physical
accelerators and model-level training graphs are planned, not implemented.

AvanT is not a GPU simulator, cloud orchestrator, IaaS platform or control plane. It is an
attempt to define an **artificial computing architecture**: a system in which a workload can
describe what it needs, AvanT can construct an executable artificial device or system around
that need, measure the result, and evolve the architecture when the measurement says it
should. AI and tensor workloads are a supported class, not the only class.

The existing foundation remains valid. Discovery, planning, reservations, the host-memory
engine, the CPU runtime and the construction engine are reused rather than replaced.

## 1. Design thesis

Conventional systems force every model through the same physical machine shape. AvanT should
make the computational shape a variable:

```text
workload intent
      |
      v
candidate artificial architectures
      |
      v
construction + validation
      |
      v
real execution and measurement
      |
      v
bottleneck analysis and recommendation
      |
      +----> evolve the architecture
```

The unit of design is not a container, VM or cluster. It is a **computational architecture**:
processing units, memory hierarchy, interconnects, queues, scheduling policy, execution
backend and provenance, composed into something that can execute.

The central rule is unchanged: logical capacity is not physical capacity. A software GPU is
not a GPU. A simulated device is not a measured device. A constructed architecture is useful
only when its execution path is real and its provenance is explicit.

## 2. What AvanT is not

- It is not a claim to fabricate silicon or create physical CPUs, GPUs, RAM or VRAM.
- It is not a GPU emulator that reports emulated execution as accelerator performance.
- It is not a scheduler that hides every remote failure behind a single queue.
- It is not a model compiler or kernel generator in the current increment.
- It is not a system that aggregates unrelated machines and calls the sum measured capacity.

The ambition is larger than a conventional resource manager, but the evidence rules stay
strict.

## 3. Target stack

```mermaid
flowchart TD
    Intent["Workload intent and AI graph"] --> Space["Architecture space"]
    Space --> Construct["Artificial Hardware Construction Engine"]
    Construct --> Device["Compiled artificial device"]
    Construct --> System["Artificial system / capacity fabric"]
    Device --> Evolution["Architectural Evolution Engine"]
    System --> Evolution
    Evolution --> Runtime["Execution runtime and scheduler"]
    Runtime --> Local["Local CPU / GPU / NPU backends"]
    Runtime --> Remote["Remote and distributed backends"]
    Evolution --> Measure["Measured results and bottleneck model"]
    Measure --> Space
```

### 3.1 Workload intent

The current `avant.workload/v1` contract describes an operation DAG with:

- graph identity and version;
- named inputs, tensor shapes, dtypes and optional values;
- named nodes, operations, input edges and operation parameters;
- named outputs and retained output values.

The next extension should add:

- model or training-graph identity and version;
- sparsity, quantization and layout constraints;
- training, fine-tuning, inference or data-processing intent beyond metadata;
- latency, throughput, memory and isolation constraints;
- data-locality hints and checkpoint/state requirements.

The current `avant.evolution/v1` request is intentionally smaller: workload class, operation,
dtype, matrix size, target threads and timeout. The workload class is metadata in this
prototype, not a model-graph analyzer. Operation-level graphs are real; model-level training
graphs are not.

### 3.2 Architecture space

The architecture space contains composable computational components:

| Component | Examples | Current state |
| --- | --- | --- |
| Processing units | general, matrix, tensor, vector, reduction, transform | Constructed and validated |
| Memory hierarchy | host staging, scratchpad, device, unified, peer, remote | Host memory executable; other domains are boundaries |
| Interconnects | host memcpy, chip-to-chip, fabric, network | Synchronous local host memcpy only |
| Queues | FIFO dispatch, depth and policy | FIFO validated; execution is one synchronous request |
| Controllers | memory controller, dispatch controller, scheduler | Structural model; no independent controller runtime |
| Backends | CPU matmul, software GPU, CUDA, HIP, Vulkan, SYCL, remote | CPU only |
| Provenance | physical, logical, software, simulated | Explicit in every report |

A future architecture document should be able to describe hierarchical memory, multiple
devices, topology, dataflow and execution policy without pretending those features are already
executable. Compilation must lower each component to a real backend or reject it.

### 3.3 Construction engine

The implemented construction engine is the first executable layer of the target stack:

```text
avant.architecture/v1
      -> parse and validate
      -> resolve units, memory, links and queues
      -> validate measured capacity and backend support
      -> avant.compiled/v1
      -> register device
      -> execute a real workload
```

It composes software-defined processing units, host-backed memory spaces, local synchronous
interconnects and FIFO queues. A compiled device with `executable=true` is configured, not
operational; only a successful execution makes it available.

See [construction-engine.md](construction-engine.md).

### 3.4 Artificial capacity fabric

A single host is not the end state. The target capacity model composes:

- multiple physical CPUs and GPUs on one host;
- multiple hosts and remote nodes;
- distributed host memory and future device memory;
- remote execution backends;
- constructed artificial devices layered over measured capacity.

Each capacity claim must carry:

| Field | Meaning |
| --- | --- |
| `domain` | CPU, host memory, device memory, interconnect, queue or storage |
| `provenance` | `measured`, `declared`, `simulated` or `unavailable` |
| `scope` | process, host, node, cluster or artificial system |
| `amount` | units or bytes, with the measurement source |
| `topology` | locality, link class, latency and bandwidth evidence |
| `trust` | who measured or declared it, and when |
| `lifetime` | reservation, lease or availability window |

Aggregation must be topology-aware. Two 1 TiB nodes linked by a slow network are not a
2 TiB local-memory device. Two GPUs without peer access are not one device. The system must
report the artificial view and the physical evidence behind it separately.

A future `avant.capacity/v1` contract should let a node advertise measured and declared
capacity. A future `avant.system/v1` contract should compose nodes into one artificial system
with placement, locality and failure boundaries. Neither is implemented in this increment.

### 3.5 Architectural Evolution Engine

The evolution engine turns architecture design into a measured loop:

1. Analyze the workload intent and local capacity.
2. Generate candidate architectures.
3. Construct and validate each candidate.
4. Execute the workload on every executable candidate.
5. Compare measured wall time and correctness evidence.
6. Identify bottlenecks and unsupported paths.
7. Select the best measured candidate.
8. Preserve the report so a later phase can search, mutate and re-measure.

The current implementation is a deterministic, rule-based prototype. It generates a serial
reference, a parallel CPU candidate, a software tensor candidate and, when useful, a wide
software-GPU or hierarchical-memory probe. It measures real local execution and never invents
latency. It is not yet a genetic search, Bayesian optimizer or model-level autotuner.

See [evolution-engine.md](evolution-engine.md).

### 3.6 Execution runtime

The runtime must eventually provide:

- placement of operations across constructed devices;
- queueing, admission and cancellation;
- memory allocation and transfer across a hierarchy;
- topology-aware scheduling and data locality;
- isolation and reservation scopes that survive beyond one process;
- failure detection, retry and degraded modes;
- measured telemetry with provenance.

Today the CPU runtime executes one synchronous `cpu-matmul` request at a time.
Tensor workload graphs add dependency-ready intra-graph scheduling: independent
nodes share the worker budget while dependent nodes wait. Queue depth is still a
validated configuration limit, not an asynchronous concurrent scheduler. This is
a deliberate executable slice, not the final runtime.

## 4. AI-native specialization

AvanT should eventually generate architectures around AI work, not merely run AI work on a
generic CPU:

| Workload | Architectural direction | Current state |
| --- | --- | --- |
| Inference | tensor units, low-latency queues, weight locality, mixed precision | Software tensor candidate; CPU kernels only |
| Training | high-bandwidth memory, collective fabric, checkpoint locality | Rejected without a real accelerator backend |
| Fine-tuning | memory hierarchy, adapter locality, elastic capacity | Rejected without a real accelerator backend |
| Attention | tiled tensor units, reduction units, on-chip reuse | Operation registered as proposed; no kernel |
| Matrix computation | matrix/tensor units, tiling, cache-aware scheduling | Real CPU matmul |
| Data processing | vector/reduction units, streaming memory | Proposed |
| Distributed model execution | topology-aware placement, collective links, failure domains | Research required |

The long-term goal is that a model can receive a different artificial architecture at
different stages of its lifecycle, with measured evidence for why that architecture was
selected.

## 5. Expandability versus performance

Adding capacity is not automatically an improvement. Artificial computing adds:

- communication latency;
- memory-transfer overhead;
- synchronization;
- scheduling overhead;
- network bandwidth limits;
- resource contention;
- distributed failure and coordination complexity.

AvanT should investigate these mitigations:

- hierarchical memory and explicit staging;
- data locality and placement constraints;
- workload-aware distribution;
- adaptive execution and queue policy;
- communication coalescing and overlap;
- architectural specialization;
- measured cost models rather than assumed linear scaling.

The evolution engine already reports when additional threads or units do not beat the serial
reference, when the workload is too small, and when every candidate uses the same CPU backend.
That is the beginning of an honest cost model.

## 6. Contracts and boundaries

| Contract | Status | Purpose |
| --- | --- | --- |
| `avant.capabilities/v1` | Implemented | Measured local host capabilities |
| `avant.plan/v1` | Implemented | Advisory feasibility |
| `avant.fabric/v1` | Implemented | Logical pools over measured capacity |
| `avant.device/v1` | Implemented | Artificial device model |
| `avant.architecture/v1` | Implemented | Desired composable architecture |
| `avant.compiled/v1` | Implemented | Validated composition and rejection evidence |
| `avant.execution/v1` | Implemented for CPU | Measured execution report |
| `avant.evolution/v1` | Experimental | Candidate construction, measurement and recommendation |
| `avant.workload/v1` | Planned | Model-level workload intent and graph |
| `avant.capacity/v1` | Planned | Measured/declared local and remote capacity claims |
| `avant.system/v1` | Planned | Composed multi-node artificial system |
| `avant.topology/v1` | Planned | Links, locality and failure domains |

All new contracts should be additive and versioned. A caller must be able to distinguish
measured, experimental, simulated and unavailable data without reading prose.

## 7. Implementation phases

### Phase A — Executable construction (implemented)

- `avant.architecture/v1` and `avant.compiled/v1`.
- CPU-backed processing units, host memory, local interconnects and FIFO queues.
- Real execution and rejection evidence.
- Software GPU with explicit software provenance.

**Exit criteria:** construct and execute a CPU-backed device; reject unsupported units,
backends, memory and interconnects; pass tests and installed consumer checks.

### Phase B — Architectural evolution prototype (implemented, experimental)

- Workload analysis over measured local capacity.
- Rule-based candidate generation.
- Real candidate construction and execution.
- Measured comparison, bottleneck report and recommendation.
- `avant.evolution/v1` and `avant evolve`.

**Exit criteria:** at least one candidate executes, the recommendation is based on measured wall time,
unsupported workloads produce a useful rejection report, and no software result is labeled as
physical accelerator performance.

### Phase C — Model-level workload intent (next)

- `avant.workload/v1` operation DAG and tensor metadata.
- Attention, reduction and element-wise kernels or explicit rejection.
- Memory-pressure and data-locality analysis.
- Candidate generation driven by graph structure rather than hand-written
  configuration flags.

### Phase D — Artificial capacity fabric

- `avant.capacity/v1` node manifests with measured/declared provenance.
- `avant.system/v1` composition of multiple local and remote nodes.
- Topology-aware placement and no double counting.
- Distributed memory and execution boundaries.
- External consumers of versioned contracts, with no mandatory control plane.

AvanT does not own provisioning, identity, tenancy, billing, quotas, storage services or
network policy. Those are external-platform responsibilities, not artificial-hardware
construction responsibilities.

### Phase E — Physical accelerator backends

- CUDA, HIP, Vulkan or SYCL discovery and execution.
- Device-memory allocation and transfer measurement.
- Backend-gated tests on real hardware.
- Honest fallback and rejection rules.

### Phase F — Adaptive architecture search

- Candidate mutation, pruning and search policy.
- Measured cost model and bottleneck feedback.
- Workload-aware architecture recommendation.
- Reproducible experiment records and regression thresholds.

## 8. Maturity matrix

| Capability | Maturity | Evidence |
| --- | --- | --- |
| Host CPU/RAM discovery | Implemented and verified | capability tests |
| CPU matmul execution | Implemented and verified | execution tests |
| Architecture parsing and compilation | Implemented and verified | `avant.architecture/v1`, tests |
| Host memory construction | Implemented and verified | `ConstructedMemory`, tests |
| Software GPU composition | Implemented, CPU-backed | `software_emulation: true` |
| Evolution candidate generation | Experimental | evolution tests |
| Measured evolution recommendation | Experimental | Real wall-time comparison |
| Physical GPU backend | Unavailable | Rejected with reasons |
| Distributed capacity | Planned | No implementation |
| Model graph analysis | Planned | No implementation |
| Kernel generation | Planned | No implementation |

## 9. Non-claims

AvanT does not currently:

- create physical CPUs, GPUs, RAM or VRAM;
- execute attention, training or fine-tuning kernels;
- provide a physical GPU, CUDA, HIP, Vulkan or SYCL backend;
- aggregate multiple machines into one measured memory or compute device;
- generate kernels or compile model graphs;
- perform asynchronous distributed scheduling;
- claim that a software GPU is accelerator hardware;
- claim that the fastest measured candidate is universally optimal.

Those are targets. The implemented system is the first executable, measured layer of that
target.
