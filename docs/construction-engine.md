# Artificial hardware construction engine

**Status:** Phase 1-5 are implemented for CPU-backed software devices. Phase 6 (physical
GPU backends and distributed device construction) is not implemented. The engine composes
real software execution structures; it does not generate silicon, CUDA kernels or a new
physical device.

## 1. What the engine does

The construction engine turns a declarative `avant.architecture/v1` document into a
validated `avant.compiled/v1` composition:

```text
architecture definition
  -> processing-unit composition
  -> memory architecture
  -> interconnect validation
  -> backend mapping
  -> capability validation
  -> runtime composition
  -> device registration
  -> execution validation
```

A compiled device with `executable: true` is **configured**, not operational. The registry
moves it to `available` only after a real execution succeeds. A configuration that cannot
be mapped to an implemented backend is returned as a rejection report with
`executable: false`, `state: unavailable` and explicit reasons.

The engine extends the existing device model, hardware builder, operation registry,
host-memory engine, CPU runtime and public APIs. It does not replace them.

## 2. `avant.architecture/v1`

The document is backend-independent. A complete example is in
`tests/fixtures/architecture-cpu-v1.json`.

```json
{
  "schema": "avant.architecture/v1",
  "id": "cpu-matrix-v1",
  "kind": "cpu",
  "provenance": "physical",
  "workload": "inference",
  "backend": "cpu-matmul",
  "processing_units": [
    {
      "id": "mpu:matrix:0",
      "kind": "matrix",
      "count": 1,
      "threads": 1,
      "operations": ["matmul"],
      "dtypes": ["uint64"],
      "execution": "auto"
    }
  ],
  "memory_spaces": [
    {
      "id": "host:0",
      "domain": "host_ram",
      "bytes": 8388608,
      "alignment": 64,
      "local": true,
      "owner": "cpu-matrix-v1"
    }
  ],
  "interconnects": [
    {
      "id": "link:host",
      "from": "mpu:matrix:0",
      "to": "host:0",
      "mechanism": "host_memcpy",
      "synchronization": "synchronous",
      "local": true
    }
  ],
  "queues": [
    { "id": "queue:0", "depth": 4, "policy": "fifo" }
  ],
  "scheduling": {
    "policy": "fifo",
    "isolation": "process-local"
  }
}
```

`kind` is `cpu`, `gpu`, `software_gpu`, `heterogeneous` or `artificial`. A physical `gpu`
request is rejected because no physical GPU backend exists. `software_gpu` composes a
CPU-backed software device and is always reported with `software_emulation: true`.
`heterogeneous` and `artificial` are explicit labels for multi-unit CPU compositions; they
do not imply physical accelerator capacity.

`workload` is intent metadata (`general`, `inference`, `training`, `fine-tuning`,
`attention`, `memory-intensive`, or a caller-defined label). It does not make the current
engine an autotuner and does not claim that one architecture is optimal for every workload.

## 3. Processing units

Each unit declares a kind, count, worker threads, operations, dtypes and execution mapping.

| Kind | Current executable capability | Notes |
| --- | --- | --- |
| `general` | Cross-category CPU operations | General software lane; not a new physical core |
| `matrix` | `matmul` | Primary CPU-backed matrix unit |
| `tensor` | `matmul`, `attention`, `layer_norm`, `softmax`, `gelu` | Software tensor unit; same measured CPU backend |
| `vector` | Element-wise and activation operations | Real CPU kernels; not a new physical vector core |
| `reduction` | `reduce_sum`, `reduce_mean`, `reduce_max` | Axis reductions on the CPU |
| `transform` | `transpose`, `reshape` | Layout transforms on the CPU |
| `parallel` | `matmul` | Scheduling shape over CPU worker threads |

A unit is executable only when **every** declared operation/dtype pair has an implemented
backend. Naming a unit `tensor` does not create tensor cores. Requesting an unsupported
operation, dtype, unit kind or execution mapping makes the unit non-executable and rejects
the device.

`count * threads` contributes to `worker_threads`. The total must fit the measured
effective CPU capacity for this process. Logical units never increase the physical core
count.

## 4. Memory architecture

Memory spaces are explicit domains, not interchangeable byte pools.

| Domain | Current implementation |
| --- | --- |
| `host_ram` | Real `HostMemoryEngine` with alignment, accounting and a per-space limit |
| `tensor_memory` | Host-backed tensor arena; selectable by workload execution |
| `shared_memory` | Host-backed shared arena |
| `unified_memory` | Host-backed unified arena |
| `pinned_host` | No allocator; unavailable |
| `device_memory` | No allocator; unavailable |
| `peer_memory` | No allocator; unavailable |
| `remote_memory` | No transport or allocator; unavailable |

Host-backed spaces are bounded by measured effective host memory. The sum of requested
host spaces must not exceed the measured effective availability. Each space records an
owner, an alignment, a locality and an allocator name.

`ConstructedMemory` provides:

- `allocate(space, bytes, alignment)` with RAII ownership and limit enforcement.
- `stats(space)` with current and peak bytes.
- `transfer(from, to, source, destination, bytes)` for measured host-to-host `memcpy`.
  The returned `MemoryTransferReport` records the selected link, mechanism,
  synchronization, measured duration in nanoseconds and microseconds, derived bandwidth,
  declared bandwidth/latency when present, and `verified` after comparing the destination
  bytes.

A memory-to-memory transfer requires a declared interconnect whose endpoints are both
host-backed. Cross-domain transfer is unsupported. Host RAM is never presented as VRAM. A
failed allocation or transfer does not fabricate capacity.

## 5. Interconnect

Interconnect descriptors connect processing units and memory spaces. They record:

- endpoints and topology (`from`, `to`);
- transfer mechanism (`host_memcpy` or `memcpy` in this build);
- synchronization (`synchronous` only);
- locality (`local` or remote);
- optional bandwidth and latency, with `measured` indicating whether the values came from
  a real observation.

The engine supports host `memcpy` only. An interconnect with a non-host-backed endpoint is
compiled as unsupported because no device-memory transport exists. PCIe, NVLink, network and
asynchronous transfer requests are rejected. A transfer is never modeled as instantaneous:
`ConstructedMemory` measures duration and derives bandwidth when the operation is performed,
then verifies the destination bytes. Unknown bandwidth or latency is reported as zero with
`measured: false`, not invented.

### Measuring a transfer

```cpp
auto compiled = avant::compile_architecture(architecture).value();
avant::ConstructedMemory memory(compiled);
auto report = memory.transfer("host:0", "host:1", 4096);
```

`ConstructedMemory::transfer` allocates two host buffers in the named spaces,
performs the copy, verifies the bytes and emits `avant.transfer/v1`. A
`StatusCode::invalid_argument` means the link or option is invalid; a
`resource_exhausted` or `unsupported` status means the architecture or
allocation is infeasible. The report is evidence from one local run; it is not a benchmark
of a physical interconnect.

## 6. Queues and scheduling

An architecture declares one or more FIFO queues with a positive depth. `execute` selects
the requested queue, or the first available queue. Unsupported queue policies and
scheduling policies are rejected. `isolation` is currently `process-local` only.

The current executor runs one request synchronously. Within that request,
independent workload nodes are scheduled dependency-ready up to the worker
budget. Queue depth is still a validated configuration limit, not a claim of an
asynchronous concurrent multi-tenant scheduler. This limitation is reported in
every compiled device.

## 7. Artificial CPU construction

A CPU architecture composes logical processing units over measured host CPU capacity:

- worker threads are bounded by effective CPU capacity;
- the host-memory limit is bounded by measured effective host memory;
- execution uses the configured CPU backend (`cpu-matmul` for the legacy matrix
  path, `cpu-kernel` for tensor graphs);
- resource limits and process-local reservations still apply;
- a logical CPU unit is not an additional physical core.

A valid CPU composition can execute the operation set implemented by `avant::compute`:
matrix, element-wise, activation, reduction, transform and attention operations. The
`cpu-matmul` backend remains the integer matrix reference path; `cpu-kernel` serves the
tensor operation graph.

## 8. Artificial GPU construction

A `software_gpu` architecture composes matrix/tensor units, host staging memory, a
synchronous interconnect and FIFO dispatch queues. It executes through the
configured CPU backend and reports `software_emulation: true`.

The compiled device and execution report carry:

```json
{
  "kind": "software_gpu",
  "provenance": "software",
  "backend": "cpu-matmul",
  "execution_class": "cpu",
  "software_emulation": true
}
```

The report also contains a warning that execution is software execution on the host CPU,
not physical GPU acceleration. No CUDA, HIP, Vulkan or SYCL backend is present. No device
VRAM is allocated or reported. The `ExecutionBackend` interface is the extension point for
future physical backends; unavailable backend IDs fail closed.

## 9. Compilation, registration and execution

`compile_architecture` validates:

1. schema, identifiers and component uniqueness;
2. processing-unit capability and dtype support;
3. measured effective CPU and host-memory bounds;
4. host-memory availability and total limits;
5. interconnect endpoints, mechanism, locality and synchronization;
6. backend availability;
7. queue policies and scheduling/isolation modes;
8. connectivity from every executable unit to available host memory.

`DeviceRegistry` stores compiled devices, rejects duplicate IDs and tracks lifecycle state.
`execute_device` validates the device, selects a compatible unit, memory space and queue,
creates the backend, runs the workload, and returns an `avant.execution/v1` report with
`device_kind`, `execution_class`, `processing_unit`, `queue_id`, `memory_space` and
`software_emulation`.

A successful execution through the registry moves the device from `configured` to
`available`. A failed execution does not.

## 10. API

```cpp
#include "avant/construction/construction.hpp"

auto architecture = avant::parse_architecture(document).value();
auto compiled = avant::compile_architecture(architecture).value();
if (compiled.executable) {
  avant::DeviceExecutionRequest request;
  request.matrix_size = 32;
  auto report = avant::execute_device(compiled, request);
}
```

`compile_architecture` emits `avant.compiled/v1`. `execute_device` compiles,
registers and runs one workload, then emits `avant.execution/v1`.

The overload `compile_architecture(spec, cpu)` compiles against an already
measured host snapshot. The AHNR engine uses it so validation and compilation
cannot disagree after a second memory measurement.

Status mapping:

- `ok`: configured/executable, or execution succeeded;
- `resource_exhausted` / `unsupported`: architecture rejected or resource-limited;
- `internal` / `unavailable`: execution ran but failed, was cancelled or timed out;
- `invalid_argument`: document or parameter error.

## 11. Tensor workload execution

`execute_workload(device, request)` accepts an `avant.workload/v1` document and
executes it on a compiled device. It selects a default host-backed memory space
(the first available space whose connected units support every node without an
explicit space, then the first space with any executable unit, or
`request.memory_space`), selects a queue, checks the worker-thread limit, creates
a `ConstructedMemory`, and supplies the compute layer with:

- an allocator for the default space and an allocator for each named host-backed
  space;
- a placement selector that honors each node's optional `unit` and
  `memory_space`, or chooses the first compatible executable unit when they are
  absent;
- a transfer function that performs a measured, verified host `memcpy` over the
  declared interconnect when a node input lives in another space;
- the queue id, device id, backend and execution class;
- the timeout and cancellation token.

The result is an `avant.workload-execution/v1` report. Per-node reports name the
unit, backend and memory space that actually ran, plus the assigned worker count,
input-transfer bytes and time. A graph-level `transfers` array records the
measured cross-space copies. A node that requests a unit not connected to its
requested space fails instead of being silently rerouted. The same path is exposed through
`execute_workload(compiled_device, request)`, the Python `Runtime.execute()`
method and the C ABI machine execution call.

Independent nodes run concurrently within the requested worker budget. A single
ready node receives the full budget; independent ready nodes share it. Node
reports remain in deterministic topological order, and `scheduler` plus
`max_active_nodes` record whether overlap occurred. This is intra-graph
scheduling, not an asynchronous queue or a multi-tenant scheduler. Every
transfer is still a local host `memcpy`.

See [compute-engine.md](compute-engine.md) for the tensor, operation and graph
contracts.

## 12. Use by the Architectural Evolution Engine

The experimental `evolve_architecture` API uses this engine directly: it generates an
`ArchitectureSpec`, calls `compile_architecture`, registers executable candidates in a
`DeviceRegistry`, executes them with `execute_device`, and compares the measured results. The
construction engine remains the only device-composition path; evolution does not bypass
validation or create a second execution stack.

See [evolution-engine.md](evolution-engine.md).

## 13. Tests and evidence

Behavioral tests cover:

- a valid CPU device is constructed and executes a real `matmul`;
- a software GPU executes and is reported as CPU-backed software emulation;
- unsupported units are not executable and cannot execute;
- unsupported operations, dtypes, backends, interconnects and scheduling modes are rejected;
- memory allocation limits and measured host transfers;
- duplicate registration rejection;
- successful execution changes registry state to `available`;
- timeout termination followed by successful re-execution, proving cleanup;
- malformed and unknown-schema documents are rejected;
- installed-package consumers can construct and execute a device.

See `tests/test_main.cpp`, `tests/fixtures/architecture-*.json`,
`tests/fixtures/heterogeneous-architecture.json`,
`tests/fixtures/workload-attention.json` and the `avant_architecture_*` and
`avant_hardware_*` CTest entries.

## 14. Phase status

| Phase | Status |
| --- | --- |
| 1. Construction contracts and architecture | Implemented |
| 2. Processing units and executable CPU-backed devices | Implemented |
| 3. Artificial memory and interconnect abstractions | Implemented for host memory and synchronous host memcpy |
| 4. Artificial GPU composition and operation dispatch | Implemented as CPU-backed software execution |
| 5. Hardware compilation/composition pipeline | Implemented as software composition |
| 6. Physical GPU backend and distributed construction | Not implemented |

## 15. Limitations

- CPU tensor kernels implement the documented operation set; physical accelerator
  kernels are not implemented.
- Vector, reduction and transform units execute real CPU kernels but are not
  separate physical instruction sets.
- A software GPU is not physical GPU acceleration and has no VRAM.
- Physical CUDA, HIP, Vulkan and SYCL backends are interface boundaries only.
- Interconnect support is local synchronous `memcpy`; no PCIe, NVLink or network transport.
- No asynchronous queues, concurrent multi-tenant scheduler or machine-wide reservations.
  Independent nodes inside one graph do run dependency-ready under the worker budget.
- No kernel generation, code generation or autotuning.
- No distributed device construction or remote memory.
- The engine composes software execution structures; it does not create physical silicon or
  additional hardware capacity.
