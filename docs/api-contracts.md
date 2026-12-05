# AvanT API contracts

**Status:** `avant.capabilities/v1`, `avant.fabric/v1`, `avant.plan/v1` and
`avant.execution/v1` are implemented as CLI JSON output. A richer execution request envelope
and the C ABI are proposed and not implemented.

## 1. Versioning rules

- Every contract has a `schema` field.
- Major version changes are breaking; additive fields are allowed within a major version.
- Receivers ignore unknown fields for forward compatibility.
- Receivers fail closed when a required field is missing or invalid.
- A capability negotiation happens before a request that needs optional features.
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
    "host_memory": {
      "total_bytes": 16773596160,
      "available_bytes": 14417248256
    }
  },
  "backends": [
    {
      "id": "cpu",
      "available": true,
      "detail": "Host CPU discovery and the CPU matrix-multiplication runtime are available."
    },
    {
      "id": "gpu",
      "available": false,
      "detail": "No GPU discovery or GPU execution backend is compiled in this build. No GPU capacity is reported."
    }
  ],
  "limitations": [
    "This report contains measured host CPU and host RAM only.",
    "Host RAM is not device VRAM and is never reported as VRAM.",
    "No simulated or virtual capacity is included.",
    "GPU, device memory, profiler and distributed execution are not implemented in this milestone."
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
| `cpu.host_memory.total_bytes` | Yes | Host RAM total |
| `cpu.host_memory.available_bytes` | Yes | Host RAM available at probe time; a snapshot |
| `backends[].id` | Yes | Backend identifier |
| `backends[].available` | Yes | True only if a real backend probe passed |
| `backends[].detail` | Yes | Human-readable status |
| `limitations` | Yes | Explicit boundaries; must not be omitted to look better |

A report with `gpu.available = true` is invalid until a real GPU backend exists.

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
      "framework_adapters": ["native-cli"],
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
    { "id": "native-cli", "status": "implemented", "detail": "Versioned JSON contracts." }
  ],
  "capabilities": {
    "workloads": ["cpu-matmul"],
    "distributed_execution": false,
    "reservations": false,
    "cancellation": false,
    "telemetry": "process-local"
  },
  "allocation": {
    "reservation_supported": false,
    "oversubscription": false,
    "capacity_basis": "measured_snapshot"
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
- Capacity is a snapshot; no reservation is implied.

## 4. `avant.plan/v1`

### 5.1 Current CLI JSON example

```json
{
  "schema": "avant.plan/v1",
  "request": {
    "workload": "cpu-matmul",
    "framework": "native-cli",
    "cpu_cores": 2,
    "ram_bytes": 1073741824,
    "gpu_count": 0,
    "vram_bytes": 0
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
missing backend. It never substitutes host RAM for VRAM. An unsupported workload or framework also
produces `feasible: false` with an explicit reason. The `workload`, `framework` and
`selected_backend` fields are additive within `avant.plan/v1`.

### 4.2 Proposed reservation fields (not implemented)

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

## 5. `avant.execution/v1` (implemented for CPU)

### 5.1 Current CLI JSON example

```json
{
  "schema": "avant.execution/v1",
  "workload": "cpu-matmul",
  "succeeded": true,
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
    "Working set is estimated as three uint64 matrices plus vector overhead.",
    "Thread utilization is measured for this process only; it is not a hardware telemetry feed."
  ]
}
```

### 5.2 Field rules

| Field | Required | Meaning |
| --- | --- | --- |
| `schema` | Yes | Must be `avant.execution/v1` |
| `workload` | Yes | `cpu-matmul` in this release |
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
| `reasons` / `warnings` | Yes | Must state measurement and reservation boundaries |

A report must not be used to claim GPU, VRAM, device-memory or host-wide telemetry. Those
fields do not exist in this contract.

### 5.3 Proposed richer request envelope

A future additive contract should carry artifacts, resources, constraints, checkpoints and a
telemetry endpoint. The current CLI accepts only a built-in workload, matrix size, thread count
and optional RAM bound. Do not send cloud credentials or plain-text secrets in a future
`environment` map; use a secret reference.

### 5.4 Cancellation (proposed)

Cancellation is not implemented in 0.3.0. A future request/response pair must define a bounded
cancellation guarantee and the state after cancellation. Until then, callers must treat
execution as non-cancellable.

## 6. Error model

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

## 7. C ABI sketch (proposed, not implemented)

The C ABI is for trusted native embedding. It must not expose C++ types.

```c
/* Proposed; not present in this repository. */
#include <stddef.h>
#include <stdint.h>

typedef struct avant_client avant_client;

typedef struct avant_slice {
  const char* data;
  size_t size;
} avant_slice;

typedef struct avant_error {
  uint32_t struct_size;
  int32_t code;
  avant_slice message;
} avant_error;

int avant_client_create(avant_slice endpoint, avant_client** out_client,
                        avant_error* out_error);
int avant_client_destroy(avant_client* client);

int avant_client_capabilities(avant_client* client, char* json_buffer,
                              size_t* inout_size, avant_error* out_error);

int avant_client_plan(avant_client* client, avant_slice request_json,
                      char* json_buffer, size_t* inout_size,
                      avant_error* out_error);
```

Rules:

- Every struct starts with `struct_size` for forward-compatible extension.
- The ABI has an `abi_version` constant and a runtime negotiation call.
- Errors are returned as codes plus a bounded message; no exceptions cross the boundary.
- Strings are UTF-8 and length-delimited; no NUL-terminated ownership assumptions.
- The client owns no caller memory beyond the call.
- The ABI is versioned independently of JSON schemas.

## 8. Compatibility matrix

| Contract | Status | Compatibility |
| --- | --- | --- |
| `avant.capabilities/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.fabric/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.plan/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.execution/v1` | Implemented (CPU) | Additive fields allowed; major bump for breaking |
| C ABI | Proposed | `abi_version` + `struct_size` negotiation |

## 9. Security rules for contracts

- Never include provider credentials, access tokens or private keys.
- Secret references are opaque identifiers resolved by the platform.
- Artifact and checkpoint URIs are not authorization grants.
- Logs must redact secret values and personal data.
- A contract does not grant permission to access a device; the platform must grant it.
- Fail closed on unknown required capabilities.
