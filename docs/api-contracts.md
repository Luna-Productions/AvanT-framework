# AvanT API contracts

**Status:** `avant.capabilities/v1`, `avant.fabric/v1`, `avant.hardware/v1`,
`avant.device/v1`, `avant.profile/v1`, `avant.build/v1`, `avant.architecture/v1`,
`avant.compiled/v1`, `avant.plan/v1`, `avant.execution/v1`, `avant.request/v1`,
`avant.evolution/v1` (experimental), `avant.workload/v1`,
`avant.workload-execution/v1`, `avant.operations/v1`, `avant.components/v1`,
`avant.ahr/v1`, `avant.ahr-validation/v1`, `avant.ahr-build/v1`,
`avant.ahr-capacity/v1` and `avant.version/v1` are implemented. The versioned
C ABI and Python, TypeScript, Rust and C# bindings are implemented. A daemon API
is proposed and not implemented.

## 1. Versioning rules

- Every contract has a `schema` field.
- Major version changes are breaking; additive fields are allowed within a major version.
- Receivers ignore unknown fields for forward compatibility.
- Receivers fail closed when a required field is missing or invalid.
- A capability negotiation happens before a request that needs optional features.
- `avant.version/v1` is the small version response:
  `{"schema":"avant.version/v1","version":"0.4.0"}`.
- `v1alpha1` contracts may change without a major bump until promoted to `v1`.

## 2. `avant.capabilities/v1`

### 2.1 Current example

```json
{
  "schema": "avant.capabilities/v1",
  "generated_at": "2026-12-05T17:00:00Z",
  "host": {
    "os": "linux",
    "architecture": "x86_64"
  },
  "cpu": {
    "logical_cores": 4,
    "affinity_cores": 4,
    "effective_cpu_cores": 4,
    "cpu_quota_limited": false,
    "cpu_limit_source": "sched_getaffinity",
    "features": ["sse2", "fma", "avx", "aes", "avx2"],
    "feature_source": "cpuid",
    "host_memory": {
      "total_bytes": 16773596160,
      "available_bytes": 14417248256,
      "total_known": true,
      "available_known": true,
      "effective_total_bytes": 16773596160,
      "effective_available_bytes": 14417248256,
      "memory_limited": false,
      "limit_source": "host"
    }
  },
  "gpus": {
    "schema": "avant.hardware-gpu/v1",
    "generated_at": "2026-12-05T17:00:00Z",
    "host": {"os": "linux", "architecture": "x86_64"},
    "source": "linux-sysfs",
    "physical_gpus": [],
    "limitations": ["Physical GPU discovery does not provide an execution backend or expose VRAM."]
  },
  "backends": [
    {
      "id": "cpu",
      "available": true,
      "detail": "Host CPU discovery and the CPU matrix-multiplication runtime are available."
    },
    {
      "id": "cpu-kernel",
      "available": true,
      "detail": "Host CPU tensor kernels are available for 20 registered operations. Execution is software on a CPU, not GPU acceleration."
    },
    {
      "id": "gpu",
      "available": false,
      "detail": "No GPU execution backend is compiled in this build. Physical display controllers are discovered separately in gpus; no GPU capacity or VRAM is reported."
    }
  ],
  "limitations": [
    "This report separates physical host capacity from effective process/container capacity.",
    "Host RAM is not device VRAM and is never reported as VRAM.",
    "Pinned, unified and peer memory domains are not implemented.",
    "No simulated or virtual capacity is included.",
    "GPU execution, device memory, profiler and distributed execution are not implemented in this milestone. Physical GPU discovery is read-only and does not claim VRAM.",
    "CPU tensor kernels are scalar C++ loops; no vendor math library or generated accelerator code is used."
  ]
}
```

### 2.2 Field rules

| Field | Required | Meaning |
| --- | --- | --- |
| `schema` | Yes | Must be `avant.capabilities/v1` |
| `generated_at` | Yes | UTC RFC 3339 timestamp |
| `host.os` | Yes | `linux`, `windows`, `macos`, or `unknown` |
| `host.architecture` | Yes | Measured or compile-time architecture |
| `cpu.logical_cores` | Yes | Online logical cores at probe time |
| `cpu.affinity_cores` | Yes | Cores this process may run on |
| `cpu.effective_cpu_cores` | Yes | Fractional effective quota after affinity/cgroup |
| `cpu.cpu_limit_source` | Yes | Provenance for the effective CPU limit |
| `cpu.features` | Yes | Instruction-set features reported by the platform (may be empty) |
| `cpu.feature_source` | Yes | `cpuid`, `getauxval`, or `unsupported` |
| `cpu.host_memory.total_bytes` | Yes | Physical host RAM total |
| `cpu.host_memory.available_bytes` | Yes | Host RAM available at probe time |
| `cpu.host_memory.effective_total_bytes` | Yes | Effective memory ceiling |
| `cpu.host_memory.effective_available_bytes` | Yes | Effective availability; unknown is not reported as available |
| `cpu.host_memory.limit_source` | Yes | Provenance for the effective memory limit |
| `gpus.physical_gpus` | Yes | Read-only physical display controllers; never a VRAM capacity claim |
| `backends[].id` | Yes | Backend identifier |
| `backends[].available` | Yes | True only if a real backend probe passed |
| `backends[].detail` | Yes | Human-readable status |
| `limitations` | Yes | Explicit boundaries; must not be omitted to look better |

A report with `gpu.available = true` is invalid until a real GPU execution backend exists. Physical GPU discovery is not a GPU execution backend.

## 3. `avant.fabric/v1`

The fabric is the logical AI view over measured physical capacity. Full field rules and examples
are in [fabric.md](fabric.md).

```json
{
  "schema": "avant.fabric/v1",
  "generated_at": "2026-12-05T18:00:00Z",
  "host": { "os": "linux", "architecture": "x86_64" },
  "cpu": {
    "logical_cores": 4,
    "host_memory": { "total_bytes": 16777216000, "available_bytes": 13958643712 }
  },
  "compute_pools": [
    {
      "id": "cpu-ai",
      "kind": "ai-compute",
      "unit": "worker-thread",
      "backend": "cpu-matmul",
      "source": "physical",
      "physical_source": "cpu",
      "total_units": 4,
      "available_units": 4,
      "available": true,
      "workloads": ["cpu-matmul"],
      "framework_adapters": ["native-library"],
      "detail": "Logical AI compute over measured host CPU."
    }
  ],
  "memory_pools": [
    {
      "id": "host-ai-memory",
      "domain": "host_ram",
      "source": "physical",
      "total_bytes": 16777216000,
      "available_bytes": 13958643712,
      "available": true,
      "virtualized": false,
      "detail": "Host-backed memory, not device VRAM."
    }
  ],
  "framework_adapters": [
    { "id": "native-library", "status": "implemented", "detail": "Versioned AvanT native-library JSON contracts." }
  ],
  "capabilities": {
    "workloads": ["cpu-matmul"],
    "distributed_execution": false,
    "reservations": true,
    "reservation_scope": "process-local",
    "cancellation": true,
    "telemetry": "process-local"
  },
  "allocation": {
    "reservation_supported": true,
    "reservation_scope": "process-local",
    "oversubscription": false,
    "capacity_basis": "effective_snapshot"
  },
  "limitations": ["Logical pools do not add physical capacity."]
}
```

Rules:

- `compute_pools[].source` is `physical`, `virtualized` or `simulated`.
- A logical pool never increases the sum of physical capacity in its domain.
- `accelerator-ai` and `device-ai-memory` are present with zero capacity and
  `available: false` when no backend exists.
- `framework_adapters[].status` is `implemented`, `proposed`, `experimental` or `blocked`.
- `artificial` is true only for pools created by an `avant.hardware/v1` definition.
- `parent_id` names the measured parent of a logical slice; `declared_units` and
  `declared_bytes` describe simulated pools and are zero otherwise.
- The top-level `definition` is null or `{"schema":"avant.hardware/v1","applied":true}`.
- Capacity is a snapshot; no reservation is implied.

## 4. `avant.request/v1`

`parse_request(text)` reads a versioned request document. Unknown additive
members are retained for compatibility. A request document is the only input to
the planning call; explicit request fields are not combined with a separate
option set. `operation` is optional and
defaults to `matmul`. JSON object keys must be unique; the parser
rejects duplicates rather than choosing one silently.

```json
{
  "schema": "avant.request/v1",
  "workload": "cpu-matmul",
  "operation": "matmul",
  "framework": "native-library",
  "resources": {
    "cpu_cores": 2,
    "ram_bytes": 1073741824,
    "gpu_count": 0,
    "vram_bytes": 0
  }
}
```

`resources` may use exactly one of `ram_bytes`, `ram_mb` or `ram_gb`. Optional VRAM may use at
most one of `vram_bytes`, `vram_mb` or `vram_gb`; omitted VRAM means zero. Required fields are
`schema`, `resources.cpu_cores` and a RAM field. The parser rejects malformed JSON, duplicate
object keys, non-canonical numbers such as `01`, fractional CPU cores, unknown schema versions,
missing fields, conflicting units and non-positive values. A serialized request round-trips through
the same parser.

## 4.1 `avant.hardware/v1`

`create_fabric(definition)` applies a declarative artificial-hardware
definition to the measured fabric. The definition is input, not a second
fabric schema; the output remains `avant.fabric/v1`.

```json
{
  "schema": "avant.hardware/v1",
  "pools": [
    { "id": "cpu-small", "kind": "cpu", "parent": "cpu-ai", "units": 1 },
    { "id": "host-small", "kind": "host_memory", "parent": "host-ai-memory", "bytes": 1048576 },
    { "id": "sim-accelerator", "kind": "accelerator", "source": "simulated", "units": 4 },
    { "id": "sim-vram", "kind": "device_memory", "source": "simulated", "bytes": 1073741824 }
  ]
}
```

Rules:

- `pools` must contain at least one object. `id` and `kind` are required. Ids are unique and
  cannot redefine a built-in or already-created pool.
- `kind: cpu` requires positive `units`; `kind: host_memory` requires positive `bytes`.
  Their optional `parent` must be `cpu-ai` or `host-ai-memory`. The sum of slices is capped by
  the parent's effective availability, and the parent's reported availability is reduced by the
  same amount.
- `kind: accelerator` requires positive `units`; `kind: device_memory`, `pinned_memory`,
  `unified_memory` and `peer_memory` require positive `bytes`. These kinds require
  `source: simulated` and must not declare a parent.
- Simulated pools keep physical `total_units`/`total_bytes` and
  `available_units`/`available_bytes` at zero, set `available: false`, and expose
  `declared_units` or `declared_bytes`.
- CPU and host-memory slices set `artificial: true`, `parent_id`, and remain bounded by measured
  capacity. They do not add physical capacity.
- Invalid definitions exit `64`; capacity overcommit exits `2`. Output is always a complete
  `avant.fabric/v1` report with the built-in measured pools retained.

## 4.2 `avant.device/v1`

`discover_devices()` reports artificial devices, memory domains, backends and
the operation registry. `discover_devices(fabric)` applies an
`avant.hardware/v1` definition first and shows
its logical and simulated devices. A device is a logical view over measured capacity, not
additional physical capacity.

```json
{
  "schema": "avant.device/v1",
  "devices": [
    {
      "id": "cpu:0",
      "type": "cpu",
      "backend": "cpu-matmul",
      "provenance": "physical",
      "state": "available",
      "executable": true,
      "parent_id": null,
      "logical": { "units": 4, "unit": "worker-thread", "effective_units": 4, "declared_units": 0 },
      "memory": { "total_bytes": 16767213568, "available_bytes": 14207901696, "domains": ["host_ram"] },
      "mappings": [{ "resource": "cpu", "domain": "cpu", "provenance": "physical", "source": "sched_getaffinity", "units": 4, "bytes": 0 }],
      "operations": [
        { "id": "matmul", "status": "implemented", "backend": "cpu-matmul", "dtypes": ["f32", "f64", "i64", "u64"] },
        { "id": "attention", "status": "implemented", "backend": "cpu-kernel", "dtypes": ["f32", "f64", "i64", "u64"] }
      ]
    },
    {
      "id": "gpu:0",
      "type": "gpu",
      "backend": null,
      "provenance": "physical",
      "state": "unavailable",
      "executable": false,
      "logical": { "units": 0, "unit": "accelerator", "effective_units": 0, "declared_units": 0 },
      "memory": { "total_bytes": 0, "available_bytes": 0, "domains": [] },
      "operations": []
    }
  ],
  "memory_domains": [
    { "id": "host-ai-memory", "domain": "host_ram", "available": true, "local": true, "allocator": "HostMemoryEngine", "device_id": "cpu:0" },
    { "id": "device-ai-memory", "domain": "device_memory", "available": false, "local": true, "allocator": "none", "device_id": "gpu:0" },
    { "id": "remote-memory", "domain": "remote_memory", "available": false, "local": false, "allocator": "none", "device_id": null }
  ],
  "backends": [
    { "id": "cpu", "status": "available", "available": true, "operations": ["matmul"], "memory_domains": ["host_ram"] },
    { "id": "cpu-kernel", "status": "available", "available": true, "operations": ["matmul", "attention"], "memory_domains": ["host_ram", "tensor_memory"] },
    { "id": "gpu", "status": "unavailable", "available": false, "operations": [], "memory_domains": [] }
  ],
  "operations": [
    { "id": "matmul", "status": "implemented", "backend": "cpu-matmul", "dtypes": ["f32", "f64", "i64", "u64"] },
    { "id": "attention", "status": "implemented", "backend": "cpu-kernel", "dtypes": ["f32", "f64", "i64", "u64"] }
  ]
}
```

Rules:

- `state` is `defined`, `configured`, `available`, `reserved`, `busy`, `unavailable`, `failed`
  or `retired`.
- `provenance` is `physical`, `logical` or `simulated`.
- `executable` is true only when a real backend can execute at least one declared operation.
- `gpu:0` is present with zero capacity and `executable: false`; it is never replaced by CPU.
- `host_ram` and `device_memory` remain separate domains. `remote_memory` is a boundary with no
  transport.
- The operation registry marks an operation `implemented` only when a real kernel exists.

## 4.3 `avant.profile/v1`

`hardware_profiles()` lists declarative hardware profiles. Profiles describe desired
configurations and constraints, not physical promises. `parse_hardware_profile(text)`
accepts one `avant.profile/v1` document with a top-level `profile` object.

```json
{
  "schema": "avant.profile/v1",
  "profiles": [
    {
      "id": "inference",
      "category": "inference",
      "requirements": {
        "cpu_cores": 2,
        "ram_bytes": 2147483648,
        "gpu_count": 0,
        "vram_bytes": 0,
        "operations": ["matmul"],
        "dtypes": ["uint64"],
        "accelerator_required": false
      }
    },
    {
      "id": "training",
      "category": "training",
      "requirements": {
        "cpu_cores": 4,
        "ram_bytes": 8589934592,
        "gpu_count": 1,
        "vram_bytes": 17179869184,
        "operations": ["matmul"],
        "dtypes": ["float32"],
        "accelerator_required": true
      }
    }
  ]
}
```

Profiles are `general`, `inference`, `training` and `fine-tuning`. Training and fine-tuning are
rejected in this build because no GPU backend or device-memory allocator exists. A profile never
modifies model weights or performs fine-tuning.

## 4.4 `avant.build/v1`

`build_hardware(request)` validates a profile and optional overrides into a device
configuration. It emits `feasible`, `selected_device`, `selected_backend`, devices, memory domains,
reasons and warnings.

```json
{
  "schema": "avant.build/v1",
  "profile": { "id": "inference", "category": "inference" },
  "feasible": true,
  "selected_device": "cpu:0",
  "selected_backend": "cpu-matmul",
  "devices": [
    {
      "id": "cpu:0",
      "type": "cpu",
      "state": "configured",
      "executable": true,
      "profile_id": "inference",
      "logical": { "units": 2, "unit": "worker-thread", "effective_units": 2, "declared_units": 0 }
    }
  ],
  "reasons": ["Profile 'inference' fits within measured effective CPU and host-memory capacity."],
  "warnings": ["A build result is a configuration, not a reservation."]
}
```

Rules:

- Unknown profiles exit `64`.
- GPU, VRAM or accelerator-required requests are infeasible while no GPU backend exists.
- Proposed operations and unsupported dtypes are infeasible.
- CPU and RAM requests must fit measured effective capacity.
- A successful build is not a reservation and does not execute a workload.

## 4.5 `avant.architecture/v1`

`parse_architecture(text)` reads a declarative architecture and
`compile_architecture(architecture)` compiles it. The document is
backend-independent.

```json
{
  "schema": "avant.architecture/v1",
  "id": "cpu-matrix-v1",
  "kind": "cpu",
  "provenance": "physical",
  "workload": "inference",
  "backend": "cpu-matmul",
  "processing_units": [
    { "id": "mpu:matrix:0", "kind": "matrix", "count": 1, "threads": 1,
      "operations": ["matmul"], "dtypes": ["uint64"] }
  ],
  "memory_spaces": [
    { "id": "host:0", "domain": "host_ram", "bytes": 8388608,
      "alignment": 64, "local": true, "owner": "cpu-matrix-v1" }
  ],
  "interconnects": [
    { "id": "link:host", "from": "mpu:matrix:0", "to": "host:0",
      "mechanism": "host_memcpy", "synchronization": "synchronous",
      "local": true }
  ],
  "queues": [ { "id": "queue:0", "depth": 4, "policy": "fifo" } ],
  "scheduling": { "policy": "fifo", "isolation": "process-local" }
}
```

Rules:

- `schema` must be `avant.architecture/v1`.
- `id`, `processing_units`, `memory_spaces`, `interconnects` and `queues` are required.
- Component identifiers must be unique.
- `kind` is `cpu`, `gpu` or `software_gpu`. Physical `gpu` is rejected.
- Processing-unit operations and dtypes must have an implemented backend mapping.
- Host memory totals must fit measured effective host memory.
- Interconnect mechanisms and synchronization modes must be implemented.
- Queue and scheduling policies must be supported.
- Unknown, duplicate or malformed fields fail closed.

## 4.6 `avant.compiled/v1`

The construction pipeline emits a compiled composition. `executable: true` means the
configuration was validated; `state: configured` means it has not executed yet.

```json
{
  "schema": "avant.compiled/v1",
  "id": "cpu-matrix-v1",
  "kind": "cpu",
  "provenance": "physical",
  "workload": "inference",
  "backend": "cpu-matmul",
  "execution_class": "cpu",
  "executor": "cpu-runtime",
  "executable": true,
  "software_emulation": false,
  "state": "configured",
  "worker_threads": 1,
  "logical_cores": 8,
  "effective_cpu_cores": 8.0,
  "cpu_limit_source": "affinity",
  "scheduling": { "policy": "fifo", "isolation": "process-local" },
  "processing_units": [
    { "id": "mpu:matrix:0", "kind": "matrix", "count": 1, "threads": 1,
      "operations": ["matmul"], "dtypes": ["uint64"],
      "backend": "cpu-matmul", "executable": true, "reasons": [] }
  ],
  "memory_spaces": [
    { "id": "host:0", "domain": "host_ram", "bytes": 8388608,
      "alignment": 64, "local": true, "owner": "cpu-matrix-v1",
      "available": true, "allocator": "HostMemoryEngine" }
  ],
  "interconnects": [
    { "id": "link:host", "from": "mpu:matrix:0", "to": "host:0",
      "mechanism": "host_memcpy", "synchronization": "synchronous",
      "local": true, "measured": false, "supported": true }
  ],
  "queues": [
    { "id": "queue:0", "depth": 4, "policy": "fifo", "available": true }
  ],
  "reasons": ["Architecture compiled into a configured software device. Execution validation is still required before it is considered operational."],
  "warnings": [],
  "limitations": []
}
```

`avant.execution/v1` adds `device_kind`, `execution_class`, `queue_id`,
`processing_unit`, `memory_space` and `software_emulation` when the request is launched
through a compiled device.

## 4.7 `avant.evolution/v1` (experimental)

The Architectural Evolution Engine emits a measured candidate report. It is experimental:
candidate generation and recommendation are rule-based. A report with an empty
`recommended_candidate` means no architecture was recommended. The engine never applies a
recommendation: `requires_user_approval` is `true` and `applied` is `false`.

```json
{
  "schema": "avant.evolution/v1",
  "generated_at": "2026-12-05T00:00:00Z",
  "maturity": "experimental",
  "request": {
    "workload": "inference",
    "operation": "matmul",
    "dtype": "uint64",
    "matrix_size": 128,
    "target_threads": 0,
    "timeout_ms": 0,
    "search": {
      "max_candidates": 8,
      "thread_options": [],
      "unit_options": [],
      "queue_depth_options": [],
      "include_parallel": true,
      "include_software_gpu": true,
      "include_wide_composition": true,
      "include_hierarchical_memory": true
    }
  },
  "analysis": {
    "workload_class": "inference",
    "operation": "matmul",
    "dtype": "uint64",
    "matrix_size": 128,
    "target_threads": 4,
    "effective_cores": 4.0,
    "effective_memory_bytes": 14022103040,
    "working_set_bytes": 393216,
    "operation_registered": true,
    "operation_executable": true,
    "backend_available": true,
    "parallel_opportunity": true,
    "observations": ["Measured 4 effective CPU core(s); ..."]
  },
  "search": {
    "max_candidates": 8,
    "thread_options": [],
    "unit_options": [],
    "queue_depth_options": [],
    "include_parallel": true,
    "include_software_gpu": true,
    "include_wide_composition": true,
    "include_hierarchical_memory": true
  },
  "mutations": ["base", "parallel-reference", "software-tensor"],
  "reference_candidate": "reference-serial",
  "recommended_candidate": "parallel-cpu",
  "recommendation_reason": "Recommended 'parallel-cpu' because it produced the lowest measured wall time ...",
  "recommendation_speedup": 1.23,
  "selection": {
    "candidate": "",
    "applied": false,
    "requires_user_approval": true,
    "reason": "No candidate was selected; the recommendation requires user approval."
  },
  "requires_user_approval": true,
  "applied": false,
  "candidates": [
    {
      "id": "parallel-cpu",
      "strategy": "parallel-reference",
      "rationale": "Single matrix unit with multiple worker threads ...",
      "mutation": "threads=4",
      "kind": "cpu",
      "backend": "cpu-matmul",
      "state": "completed",
      "compiled": true,
      "executable": true,
      "executed": true,
      "succeeded": true,
      "worker_threads": 4,
      "wall_time_us": 1000,
      "cpu_time_us": 900,
      "checksum": 123456789,
      "working_set_bytes": 393216,
      "memory_peak_bytes": 393216,
      "node_count": 1,
      "speedup_vs_reference": 1.23,
      "reasons": [],
      "warnings": []
    }
  ],
  "bottlenecks": [
    {
      "category": "backend-homogeneity",
      "detail": "Every successful candidate uses the same cpu-matmul backend ...",
      "evidence": "All successful candidates report backend 'cpu-matmul'."
    }
  ],
  "recommendations": ["..."],
  "limitations": ["..."]
}
```

`candidates` is ordered by the deterministic candidate generation policy, not by speed.
`recommended_candidate` is the successful candidate with the lowest measured `wall_time_us`;
ties prefer fewer worker threads. `speedup_vs_reference` is measured against
`reference-serial`. If the reference fails, speedup is `0` and the report still recommends the
fastest successful candidate, if any. The recommendation is advisory only. `selection` is a
separate object: it stays empty with `applied: false` because evolution never selects or
deploys a candidate without explicit user action. `mutations` lists the distinct candidate
mutation labels; each candidate also carries its own `mutation`.

## 4.8 `avant.transfer/v1`

`ConstructedMemory::transfer()` emits one measured, verified host-memory transfer over a compiled
architecture interconnect:

```json
{
  "schema": "avant.transfer/v1",
  "from": "host:0",
  "to": "host:1",
  "link_id": "link:memory",
  "mechanism": "host_memcpy",
  "synchronization": "synchronous",
  "local": true,
  "measured": true,
  "verified": true,
  "bytes": 4096,
  "duration_ns": 2100,
  "duration_us": 2,
  "bandwidth_bytes_per_second": 2048000000,
  "declared_bandwidth_bytes_per_second": 1200000000,
  "declared_latency_ns": 80,
  "detail": "Measured host memcpy. The transfer is not modeled as instantaneous; cross-domain and remote transfers are unsupported. Transfer used interconnect 'link:memory'."
}
```

`link_id` identifies the interconnect selected for the transfer. `verified` is `true` only
when the destination bytes equal the source bytes after the copy. `bandwidth_bytes_per_second`
is derived from the measured duration; declared bandwidth and latency are copied from the
architecture and are not measurements unless the document marks them measured. A missing or
non-host interconnect is rejected rather than modeled as an instantaneous transfer.

## 4.9 `avant.workload/v1` and `avant.workload-execution/v1`

A workload graph is a versioned document:

```json
{
  "schema": "avant.workload/v1",
  "id": "attention-smoke",
  "inputs": [
    {"id": "q", "shape": [2, 2], "dtype": "f64", "values": [1, 0, 0, 1]},
    {"id": "k", "shape": [2, 2], "dtype": "f64", "values": [1, 0, 0, 1]},
    {"id": "v", "shape": [2, 2], "dtype": "f64", "values": [10, 20, 30, 40]}
  ],
  "nodes": [
    {"id": "attn", "operation": "attention", "inputs": ["q", "k", "v"],
     "params": {"causal": false}, "unit": "tpu:0", "memory_space": "tensor:0"}
  ],
  "outputs": ["attn"]
}
```

`unit` and `memory_space` are optional node affinities. When present, the runtime
must honor them or fail the node; it does not silently choose another unit or
space.

Execution emits `avant.workload-execution/v1` with `succeeded`, `state`,
`termination_reason`, device/backend identity, queue, default memory space,
`scheduler`, `threads`, `max_active_nodes`, timeout fields, wall/CPU time,
current/peak memory, per-node
unit/backend/dtype/memory-space/shape/worker-threads/wall-time/transfer/checksum
records, output tensors, a measured `transfers` array and reasons/warnings.
Each transfer names the source, destination, selected interconnect, bytes,
duration and verification result. Node records stay in deterministic
topological order even when independent nodes overlap.

See [compute-engine.md](compute-engine.md) for the full contract and examples.

## 4.10 `avant.operations/v1` and `avant.components/v1`

`operation_catalog_json()` emits the operation catalog. It is the source of truth
for the planner, builder and construction compiler.

```json
{
  "schema": "avant.operations/v1",
  "operations": [
    {
      "id": "attention",
      "category": "transformer",
      "backend": "cpu-kernel",
      "dtypes": ["f32", "f64", "i64", "u64"],
      "input_types": ["tensor"],
      "output_types": ["tensor"],
      "semantics": "Scaled dot-product attention.",
      "parameters": ["scale", "causal"],
      "min_inputs": 3,
      "max_inputs": 3
    }
  ]
}
```

`component_catalog_json()` emits the logical processing-unit kinds and the
operations they can execute:

```json
{
  "schema": "avant.components/v1",
  "components": [
    {
      "id": "tensor",
      "execution": "cpu-kernel",
      "operations": ["matmul", "attention", "layer_norm", "softmax", "gelu"],
      "dtypes": ["f32", "f64", "i64", "u64"],
      "detail": "Tensor operations for matrix products, attention and normalization."
    }
  ]
}
```

The catalogs are additive within `v1`. A consumer must reject an unknown operation id when it
would execute it; it may ignore a newly added catalog entry it does not understand. Integer
tensors are promoted to `double` for computation and converted back on write, so
floating-point operations on integer tensors are quantized reference behavior, not a claim of
exact integer semantics.

## 4.11 `avant.ahr/v1`, `avant.ahr-validation/v1`, `avant.ahr-build/v1`

`avant.ahr/v1` is the AHNR machine specification. It is parsed by
`parse_machine_spec()` and exposed through the C ABI
`avant_engine_validate_ahr_json()` and `avant_engine_build_ahr_json()`.

`avant.ahr-validation/v1` always returns a report with `valid`, `errors`,
`warnings`, `limitations` and a `capacity` object that separates `host`,
`artificial`, `backed`, `unavailable` and `execution`.

`avant.ahr-build/v1` reports `accepted`, the derived architecture, the
validation report, the compiled device and limitations. A rejected machine keeps
the full report and has no executable device.

`avant.ahr-capacity/v1` is the nested capacity contract. See
[ahr-engine.md](ahr-engine.md) for the complete shape.

## 5. `avant.plan/v1`

### 5.1 Example

```json
{
  "schema": "avant.plan/v1",
  "request": {
    "workload": "cpu-matmul",
    "framework": "native-library",
    "cpu_cores": 2,
    "ram_bytes": 1073741824,
    "gpu_count": 0,
    "vram_bytes": 0
  },
  "capacity": {
    "effective_cpu_cores": 4,
    "effective_ram_bytes": 14417248256,
    "source": "sched_getaffinity; host"
  },
  "feasible": true,
  "selected_device": "cpu:0",
  "selected_backend": "cpu-matmul",
  "reasons": [
    "Request fits within measured host CPU and available host RAM."
  ],
  "warnings": [
    "Feasibility is evaluated against a snapshot of host availability; no reservation is created."
  ]
}
```

A GPU request produces `feasible: false`, `selected_device: null`, and a reason that names the
missing backend. It never substitutes host RAM for VRAM. An unsupported workload, operation or
framework also produces `feasible: false` with an explicit reason. `operation` defaults to
`matmul`; unknown operations are rejected. The `workload`, `operation`,
`framework` and `selected_backend` fields are additive within `avant.plan/v1`.

### 5.2 Proposed distributed reservation fields (not implemented)

The following fields are proposed for a future `avant.plan/v1` additive update:

```json
{
  "schema": "avant.plan/v1",
  "request_id": "req-01",
  "feasible": true,
  "selected_device": "cpu:0",
  "reservations": [
    {
      "resource": "cpu",
      "amount": 2,
      "unit": "cores",
      "source": "physical",
      "lease_seconds": 3600
    }
  ],
  "memory": [
    {
      "domain": "host_ram",
      "bytes": 1073741824,
      "source": "physical"
    }
  ],
  "warnings": [],
  "limitations": []
}
```

`source` must be `physical`, `virtual` or `simulated`. A simulated reservation cannot satisfy a
physical requirement.

## 6. `avant.execution/v1` (implemented for CPU)

### 6.1 Example

```json
{
  "schema": "avant.execution/v1",
  "workload": "cpu-matmul",
  "device_id": "cpu:0",
  "backend": "cpu-matmul",
  "provenance": "physical",
  "succeeded": true,
  "state": "completed",
  "termination_reason": "completed",
  "started_at": "2026-12-05T17:00:00Z",
  "finished_at": "2026-12-05T17:00:01Z",
  "requested_threads": 2,
  "logical_cores": 4,
  "matrix_size": 256,
  "working_set_bytes": 1572864,
  "checksum": 18374620822,
  "wall_time_us": 84213,
  "cpu_time_us": 160112,
  "thread_utilization_percent": 95.06,
  "peak_rss_bytes": 7340032,
  "reasons": [
    "CPU matrix multiplication completed and produced a deterministic checksum."
  ],
  "warnings": [
    "Execution is checked against a host capability snapshot; no capacity reservation is created.",
    "Working set is estimated as three uint64 matrices plus alignment overhead.",
    "Thread utilization is measured for this process only; it is not a hardware telemetry feed."
  ]
}
```

### 6.2 Field rules

| Field | Required | Meaning |
| --- | --- | --- |
| `schema` | Yes | Must be `avant.execution/v1` |
| `workload` | Yes | `cpu-matmul` in this release |
| `device_id` / `backend` / `provenance` | Additive | Artificial device and real backend that produced the report |
| `device_kind` / `execution_class` | Additive | Constructed device kind and actual execution class (`cpu` in this build) |
| `queue_id` / `processing_unit` / `memory_space` | Additive | Selected composition components; `null` for the built-in CPU workload |
| `software_emulation` | Additive | True only for a CPU-backed software GPU; never physical GPU acceleration |
| `succeeded` | Yes | True only after the computation and checksum completed |
| `started_at` / `finished_at` | Yes | UTC RFC 3339 timestamps |
| `requested_threads` | Yes | Worker threads requested |
| `logical_cores` | Yes | Measured logical cores at runtime creation |
| `matrix_size` | Yes | Square matrix dimension |
| `working_set_bytes` | Yes | Estimated three-matrix working set |
| `checksum` | Yes | Deterministic result checksum |
| `wall_time_us` | Yes | Monotonic elapsed time |
| `cpu_time_us` | Yes | Process CPU time |
| `thread_utilization_percent` | Yes | Normalized 0..100, not device telemetry |
| `peak_rss_bytes` | Yes | Linux peak RSS; `0` when unavailable |
| `state` | Additive | `running`, `completed`, `cancelled`, `timed_out` or `failed` |
| `termination_reason` | Additive | `completed`, `cancellation` or `timeout` |
| `effective_cpu_cores` / `cpu_limit_source` | Additive | Effective CPU snapshot and provenance |
| `timeout_ms` / `cancelled` / `timed_out` | Additive | Timeout and cancellation evidence |
| `reservation` | Additive | Process-local lease, scope, CPU and memory |
| `memory` | Additive | Host domain, current and peak allocation bytes |
| `reasons` / `warnings` | Yes | Must state measurement and reservation boundaries |

A report must not be used to claim GPU, VRAM, device-memory or host-wide telemetry. Those
fields do not exist in this contract.

### 6.3 Proposed richer request envelope

A future additive contract should carry artifacts, resources, constraints, checkpoints and a
telemetry endpoint. The current execution API accepts a built-in workload, matrix size, thread
count, optional RAM bound and timeout; planning accepts a versioned
`avant.request/v1` document. Do not
send platform credentials or plain-text secrets in a future `environment` map; use a secret
reference.

### 6.4 Cancellation and timeout

In-process cooperative cancellation and timeout are implemented through `std::stop_token`.
Workers are joined before the report is returned, and cancellation/timeout reports have
`succeeded: false`, an explicit state and no checksum. Cross-process or distributed cancellation
is not implemented; a caller that kills the process is outside the reservation model.

## 7. Error model

All contracts use a stable error object:

```json
{
  "error": {
    "code": "avant.resource_exhausted",
    "message": "Requested 64 GiB of device memory; 24 GiB available.",
    "retryable": false,
    "details": {
      "domain": "device_memory",
      "requested_bytes": 68719476736,
      "available_bytes": 25769803776
    }
  }
}
```

| Code | Meaning | Retryable |
| --- | --- | --- |
| `avant.invalid_argument` | Malformed or contradictory request | No |
| `avant.unsupported` | Capability or backend not available | No |
| `avant.not_found` | Unknown workload, device or plan | No |
| `avant.resource_exhausted` | Measured capacity is insufficient | Maybe after change |
| `avant.unavailable` | Backend or device temporarily unavailable | Yes |
| `avant.permission_denied` | Platform denied access | No |
| `avant.cancelled` | Cancellation completed | No |
| `avant.timeout` | Deadline exceeded | Maybe |
| `avant.internal` | Unexpected implementation failure | Maybe |

## 8. C ABI

The C ABI is implemented at version 1 in `include/avant/capi/avant.h` and built
as `avant_capi` (`AvanT::capi`, `libavant.so`). It is not the sketch that older
drafts described. It exposes:

- `avant_engine` and `avant_machine` opaque handles;
- `AVANT_CAPI_ABI_VERSION` and `avant_capi_abi_version()`;
- `struct_size` / `abi_version` negotiation on growable structures;
- `avant_status` and a caller-provided `avant_error`;
- capability discovery, AHNR validation, machine build, capacity reporting and
  execution;
- caller-owned `char*` results released with `avant_string_free()`.

No C++ type, `std::string`, STL container or exception crosses the boundary.
See [c-abi.md](c-abi.md) for the complete contract, ownership rules and the Rust
fixture.

## 9. Compatibility matrix

| Contract | Status | Compatibility |
| --- | --- | --- |
| `avant.capabilities/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.fabric/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.device/v1` | Implemented (CPU device) | Additive fields allowed; major bump for breaking |
| `avant.profile/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.build/v1` | Implemented (CPU-valid profiles) | Additive fields allowed; major bump for breaking |
| `avant.architecture/v1` | Implemented (CPU/software-GPU composition) | Additive fields allowed; major bump for breaking |
| `avant.compiled/v1` | Implemented (software composition) | Additive fields allowed; major bump for breaking |
| `avant.evolution/v1` | Experimental | Additive fields allowed; candidate policy may change |
| `avant.transfer/v1` | Implemented (host memcpy) | Additive fields allowed; major bump for breaking |
| `avant.workload/v1` | Implemented (CPU graphs) | Additive fields allowed; major bump for breaking |
| `avant.workload-execution/v1` | Implemented (CPU graphs) | Additive fields allowed; major bump for breaking |
| `avant.operations/v1` | Implemented | Additive fields and catalog entries allowed |
| `avant.components/v1` | Implemented | Additive fields and catalog entries allowed |
| `avant.request/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.hardware/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.release/v1` | Implemented in release workflow | Additive fields allowed; major bump for breaking |
| `avant.plan/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.execution/v1` | Implemented (CPU) | Additive fields allowed; major bump for breaking |
| `avant.version/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.ahr/v1` | Implemented (CPU and software-GPU machines) | Additive fields allowed; major bump for breaking |
| `avant.ahr-validation/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.ahr-build/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.ahr-capacity/v1` | Implemented | Additive fields allowed; major bump for breaking |
| C ABI v1 | Implemented on Linux x86_64; built in CI elsewhere | `abi_version` + `struct_size` negotiation |

## 10. Security rules for contracts

- Never include platform credentials, access tokens or private keys.
- Secret references are opaque identifiers resolved by the platform.
- Artifact and checkpoint URIs are not authorization grants.
- Logs must redact secret values and personal data.
- A contract does not grant permission to access a device; the platform must grant it.
- Fail closed on unknown required capabilities.


## 11. Additive execution lifecycle fields

`avant.execution/v1` remains backward-compatible. Consumers may ignore these fields:

```json
{
  "state": "timed_out",
  "termination_reason": "timeout",
  "timeout_ms": 30000,
  "cancelled": false,
  "timed_out": true,
  "effective_cpu_cores": 4,
  "cpu_limit_source": "sched_getaffinity",
  "node_count": 1,
  "reservation": {
    "acquired": true,
    "scope": "process-local",
    "cpu_cores": 2,
    "memory_bytes": 100663296
  },
  "memory": {
    "domain": "host_ram",
    "current_bytes": 100663296,
    "peak_bytes": 100663296
  }
}
```

A cancellation or timeout report has `succeeded: false`, a lifecycle state, a termination reason
and no result checksum. A successful report keeps the original checksum and timing fields.


## 12. Release manifest

Tagged releases include `release-manifest.json` with schema `avant.release/v1`. It is release
metadata, not a command output. Consumers must verify each artifact's `sha256` before use.

```json
{
  "schema": "avant.release/v1",
  "version": "0.4.0",
  "tag": "v0.4.0",
  "commit": "0123456789abcdef",
  "generated_at": "2026-12-06T00:00:00.000Z",
  "artifacts": [
    {
      "name": "avant-linux-x86_64.tar.gz",
      "kind": "archive",
      "platform": "linux-x86_64",
      "size_bytes": 1234567,
      "sha256": "..."
    }
  ]
}
```

The manifest is generated by `scripts/release-manifest.mjs` from the files actually collected for
the release. It does not replace `SHA256SUMS`; both are published.
