# Compute engine

`avant::compute` is the tensor and workload execution layer. It sits above the
construction engine and below the public C++, C ABI and language-binding APIs.
It owns typed tensor storage, CPU kernels, workload graph parsing, graph
execution and the execution report.

## Layers

```text
avant.workload/v1 document
        │
        ▼
ComputeGraph (inputs, nodes, outputs)
        │
        ▼
GraphExecutionContext
  ├── allocator       → default compiled host-backed memory space
  ├── allocate_space  → allocator for a named compiled memory space
  ├── select_placement→ unit + memory space for each node
  ├── transfer        → measured cross-space copy over an interconnect
  ├── select_unit     → legacy operation + dtype unit selector
  ├── threads         → total worker budget
  ├── scheduler       → dependency-ready node scheduling
  └── timeout / token → cooperative cancellation
        │
        ▼
execute_operation(...)
        │
        ▼
avant.workload-execution/v1 report
```

The compute layer never allocates memory on its own. Every tensor allocation goes
through a `BufferAllocator` supplied by the construction runtime. This is what
keeps host-memory accounting real.

## Tensor

`avant::compute::Tensor` is a typed, host-backed multidimensional array.

| Property | Meaning |
| --- | --- |
| `shape()` | Row-major dimensions |
| `dtype()` | `f32`, `f64`, `i64` or `u64` |
| `element_count()` | Product of dimensions |
| `bytes()` | Allocated byte count |
| `get(index)` | Read one element as `double` |
| `set(index, value)` | Write one element, converted to the tensor dtype |
| `checksum()` | Deterministic FNV-1a checksum over the raw bytes |
| `values()` | Copy all elements as `double` |

Tensors are created with `create`, `from_values` or `zeros`. Copies share the same
`HostAllocation`; operations always create a new output through the allocator.

## Operations

The operation catalog is the source of truth for the planner, builder and
construction compiler.

| Operation | Category | Semantics |
| --- | --- | --- |
| `matmul` | tensor | Rank-2 matrix multiplication |
| `add` | elementwise | Equal-shape addition |
| `subtract` | elementwise | Equal-shape subtraction |
| `multiply` | elementwise | Equal-shape multiplication |
| `divide` | elementwise | Equal-shape division |
| `relu` | activation | Rectified linear unit |
| `sigmoid` | activation | Logistic sigmoid |
| `tanh` | activation | Hyperbolic tangent |
| `gelu` | activation | Tanh-approximation GELU |
| `scale` | vector | Multiply every element by a scalar |
| `vector_add` | vector | Alias for `add` |
| `vector_scale` | vector | Alias for `scale` |
| `reduce_sum` | reduction | Sum over an axis |
| `reduce_mean` | reduction | Mean over an axis |
| `reduce_max` | reduction | Maximum over an axis |
| `transpose` | transform | Swap the dimensions of a rank-2 tensor |
| `reshape` | transform | Reinterpret the element count with a new shape |
| `softmax` | reduction | Numerically stable softmax over the last dimension |
| `layer_norm` | normalization | Row-wise layer normalization |
| `attention` | transformer | Scaled dot-product attention |

All kernels are deterministic CPU implementations. Integer tensors are promoted to
`double` for computation and converted back on write. This is a reference path,
not a claim of accelerator instruction parity.

The `matmul` kernel dispatches once on dtype, reads typed storage directly and
uses an `i-k-j` loop order with a per-worker accumulator row. This keeps the
inner column loop contiguous and avoids a dtype switch per multiply. The legacy
`cpu-matmul` runtime uses the same row-accumulator shape with wrapping `u64`
arithmetic. The `attention` kernel parallelizes over query rows, keeps one score
row and one output row per worker, and uses the same contiguous `i-k-j` shape for
the value projection. All three paths remain deterministic and are measured by
the benchmark harness.

Integer tensors are therefore quantized at every write. This matters for
floating-point operations such as `softmax`, `layer_norm`, `sigmoid`, `tanh`,
`gelu` and `attention`: an integer output stores rounded values and is not a
probability or normalized tensor. Use `f32` or `f64` when the mathematical result
must be represented. The catalog still advertises the supported storage dtypes
because the kernels execute them deterministically; the quantization rule is part
of the reference contract.

Processing-unit kinds are logical composition labels, not separate instruction sets. The
`specialized` kind describes a fused-attention/normalization unit and executes the same
measured CPU kernels as `tensor`; it exists so architectures can express specialization
without claiming a physical accelerator.

`operation_catalog()` exposes the structured list. `operation_catalog_json()` and
`component_catalog_json()` are used by:

`avant.operations/v1` and `avant.components/v1` JSON reports, also available
through the C++ API, the Python bindings and the C ABI.

## Workload schema

`avant.workload/v1` describes named inputs, a directed node graph and named
outputs.

```json
{
  "schema": "avant.workload/v1",
  "id": "attention-smoke",
  "inputs": [
    {"id": "a", "shape": [2, 2], "dtype": "f64", "values": [1, 2, 3, 4]},
    {"id": "b", "shape": [2, 2], "dtype": "f64", "values": [5, 6, 7, 8]}
  ],
  "nodes": [
    {"id": "mm", "operation": "matmul", "inputs": ["a", "b"],
     "unit": "mpu:matrix", "memory_space": "host:matrix"},
    {"id": "act", "operation": "relu", "inputs": ["mm"],
     "unit": "vpu:vector", "memory_space": "host:vector"}
  ],
  "outputs": ["act"]
}
```

Rules:

- `inputs` must be non-empty.
- Every input needs `id`, `shape` and `dtype`. `values` is optional; when present
  it must contain exactly the product of the shape, and when omitted the tensor
  is zero-initialized.
- `nodes` must be non-empty and topologically acyclic.
- Node ids are unique across inputs and nodes.
- A node input may refer to an input id or to any node id; cycles are rejected
  before execution.
- `outputs` defaults to the last node when omitted.
- `params` supports `axis`, `epsilon`, `scale`, `causal` and `shape`.
- `unit` and `memory_space` are optional node affinities. When present, the
  runtime must honor them or fail the node; it never silently falls back to a
  different unit or space.
- Inputs without an affinity use the request's default memory space.

Invalid documents are rejected before execution with an explicit reason.

## Execution

`execute_graph(graph, context)` performs:

1. Validate the allocator, placement selector, thread count and timeout.
2. Compute a topological order and reject cycles.
3. Allocate all graph inputs through the default compiled memory space.
4. Build a dependency-ready queue from the validated graph. A node becomes ready
   when every node input it consumes has completed.
5. Run ready nodes under the total worker budget. A single ready node receives
   the full budget; independent ready nodes share it. Each worker:
   - resolves the input tensors and their source memory spaces;
   - asks `select_placement(node, dtype)` for an executable unit and target
     memory space, or falls back to `select_unit` when no placement is declared;
   - rejects a unit that does not support the operation/dtype or is not connected
     to the target space;
   - copies each input that lives in another space into the target space through
     the compiled interconnect and records the measured transfer;
   - runs the CPU kernel with the assigned worker count, the remaining timeout
     token and a target-space allocator;
   - records unit, backend, dtype, target space, transfer bytes/time, shape,
     worker count, wall time and checksum;
   - releases intermediate tensors after their last consumer.
6. Retain requested outputs and report current/peak memory.
7. Report `completed`, `failed`, `timed_out` or `cancelled`.

Node reports are emitted in deterministic topological order even when execution
overlaps. The scheduler is bounded by the requested `threads` value; it does not
create unbounded threads or use the queue depth as a concurrency guarantee.
Placement selectors, transfer callbacks and allocators supplied directly to
`execute_graph` must be safe to call from more than one worker when `threads > 1`.
The construction runtime's selectors, allocators and host-memory transfers meet
that contract.

Cross-space copies are real host `memcpy` operations over a declared
host-memcpy interconnect. They are measured, verified and accounted in both
spaces. A missing link, a non-host-backed space or a unit that is not connected
to the target space fails the node rather than silently rerouting it.

Cancellation and timeout are cooperative. The graph timer and any external
`std::stop_token` request a stop; kernels check it between work chunks. A
pre-cancelled operation returns `unavailable` with an `operation cancelled`
message. A graph that stops before completion reports `cancelled` or `timed_out`
and never reports a successful result checksum.

## Limits

- Benchmark graph matrices are limited to `2..2048` (`kMaxBenchmarkMatrixSize`).
- The legacy CPU matrix runtime is limited to `2..2048` (`kMaxCpuMatrixSize`).
- Tensor dimensions must be positive and are checked for element-count and byte
  overflow.
- Allocator alignment must be a power of two up to 4096 bytes.
- At most 64 output values per tensor are retained in a report; the checksum
  still covers the full tensor.
- Independent graph nodes execute concurrently up to the requested worker
  budget. A dependency chain still runs sequentially. Queue depth is a validated
  configuration limit, not a concurrency guarantee.
- Per-node placement can span multiple host-backed spaces, but every transfer
  is still a local host `memcpy`. Device memory, pinned memory, peer memory and
  remote transport remain unavailable.

## Report schema

`avant.workload-execution/v1` includes:

- `succeeded`, `state`, `termination_reason`
- `device_id`, `device_kind`, `backend`, `provenance`
- `execution_class`, `queue_id`, `memory_space`, `software_emulation`
- `scheduler` (`sequential` or `dependency-ready`), `threads`,
  `max_active_nodes`, `timeout_ms`, `node_count`
- `wall_time_us`, `cpu_time_us`
- `memory.current_bytes`, `memory.peak_bytes`, aggregated across every
  host-backed space in the constructed device
- per-node `unit`, `backend`, `dtype`, `memory_space`, `shape`,
  `worker_threads`, `wall_time_us`, `input_transfer_bytes`,
  `input_transfer_ns`, `input_transfer_us`, `checksum`
- output tensors with dtype, shape, `memory_space`, bytes, checksum and retained
  values
- a `transfers` array with `from`, `to`, `link_id`, `bytes`, `duration_ns`,
  `duration_us` and `verified`
- reasons and warnings

Retained output values are capped at 64 elements per tensor; `values_truncated`
marks the cap. The full checksum is always computed.

## Memory spaces

The construction compiler marks a memory domain as host-backed when it can be
allocated in this build:

| Domain | Host-backed | Notes |
| --- | --- | --- |
| `host_ram` | Yes | General host memory |
| `tensor_memory` | Yes | Host-backed tensor arena |
| `shared_memory` | Yes | Host-backed shared arena |
| `unified_memory` | Yes | Host-backed unified arena |
| `device_memory` | No | No device allocator |
| `pinned_host` | No | No pinned allocator |
| `peer_memory` | No | No peer transport |

Selecting a non-host-backed space is rejected. This is deliberate: a report must
not claim device memory that the process cannot allocate.

Workload nodes can name a host-backed space directly. The runtime allocates the
node output in that space and copies inputs from other spaces through a declared
interconnect. This makes a tensor-memory or split-memory composition executable
without presenting those spaces as physical VRAM.

## Testing

The unit suite covers:

- tensor creation, dtype and value access;
- every advertised operation with every advertised dtype through generated
  benchmark graphs;
- f64 matmul and element-wise operations;
- activation, scale, reduction and transpose;
- attention, causal attention, softmax and layer normalization;
- negative attention scale and pre-cancelled operation rejection;
- workload parsing, serialization and schema rejection;
- node-level unit and memory-space affinity parsing and serialization;
- heterogeneous compiled execution with tensor and vector units;
- execution in `tensor_memory`;
- split-memory execution with a measured, verified transfer over a compiled
  interconnect, plus rejection of a unit not connected to its requested space;
- dependency-ready scheduling of independent nodes, deterministic topological
  report order, per-node worker budgets and JSON scheduler evidence;
- concurrent execution of independent graphs with deterministic checksums;
- deterministic output values, `node_count` and JSON report validity.

The unit suite covers operation discovery, component discovery, workload
construction and graph execution.

## Limitations

- CPU kernels only. No CUDA, HIP, Vulkan, SYCL or Metal backend is implemented.
- No operator fusion, autotuning, training loop or autograd.
- Dependency-ready scheduling is intra-graph only. Queue depth is a
  configuration limit, not an asynchronous multi-tenant scheduler.
- Integer kernels use double-precision accumulation and convert back to the
  tensor dtype. This is a reference implementation, not a bit-exact accelerator
  model.
- Distributed execution and remote memory are not implemented.
