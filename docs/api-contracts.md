# AvanT API contracts

**Status:** `avant.capabilities/v1` and `avant.plan/v1` are implemented as CLI JSON output.
`avant.execution/v1alpha1` and the C ABI are proposed and not implemented.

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
      "detail": "Host CPU discovery is available. Workload execution is not implemented in this milestone."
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
    "GPU, memory engine, runtime, profiler and distributed execution are not implemented in this milestone."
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

## 3. `avant.plan/v1`

### 3.1 Current CLI JSON example

```json
{
  "schema": "avant.plan/v1",
  "request": {
    "cpu_cores": 2,
    "ram_bytes": 1073741824,
    "gpu_count": 0,
    "vram_bytes": 0
  },
  "feasible": true,
  "selected_device": "cpu:0",
  "reasons": [
    "Request fits within measured host CPU and available host RAM."
  ],
  "warnings": [
    "Feasibility is evaluated against a snapshot of host availability; no reservation is created."
  ]
}
```

A GPU request produces `feasible: false`, `selected_device: null`, and a reason that names the
missing backend. It never substitutes host RAM for VRAM.

### 3.2 Proposed reservation fields (not implemented)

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

## 4. `avant.execution/v1alpha1` (proposed)

### 4.1 Execution request

```json
{
  "schema": "avant.execution/v1alpha1",
  "request_id": "req-01",
  "tenant_id": "tenant-01",
  "workload": {
    "id": "workload-01",
    "kind": "inference",
    "artifact": {
      "uri": "zipcloud://artifacts/abc123",
      "digest": "sha256:...",
      "format": "opaque"
    },
    "entrypoint": "main",
    "args": [],
    "environment": {}
  },
  "resources": {
    "cpu_cores": 4,
    "ram_bytes": 8589934592,
    "gpu_count": 1,
    "vram_bytes": 25769803776,
    "storage_bytes": 107374182400
  },
  "constraints": {
    "backends": ["cuda"],
    "isolation": "container",
    "max_duration_seconds": 3600
  },
  "checkpoint": {
    "uri": "zipcloud://checkpoints/abc123",
    "interval_seconds": 300
  },
  "telemetry": {
    "endpoint": "zipcloud://jobs/job-01/telemetry"
  }
}
```

Rules:

- `artifact.uri` and `checkpoint.uri` are opaque to AvanT. AvanT must not interpret cloud
  credentials or storage internals.
- `artifact.digest` is verified before execution when the backend supports it.
- `constraints.backends` is an allowlist, not a promise that every listed backend exists.
- `isolation` is a requested minimum; the platform must enforce it.
- Secrets are not placed in `environment` in plain text. Use a secret reference.

### 4.2 Execution status

```json
{
  "schema": "avant.execution/v1alpha1",
  "request_id": "req-01",
  "state": "running",
  "progress": 0.42,
  "started_at": "2026-12-05T17:00:00Z",
  "metrics": {
    "cpu_utilization": 0.81,
    "host_memory_bytes": 4294967296,
    "device_memory_bytes": 0,
    "provenance": "measured"
  },
  "error": null
}
```

States: `queued`, `validating`, `planned`, `reserving`, `starting`, `running`, `succeeded`,
`failed`, `cancelling`, `cancelled`.

`metrics.provenance` must be `measured`, `estimated` or `simulated`. A simulated metric must
not be used for billing or performance claims.

### 4.3 Cancellation

```json
{
  "schema": "avant.execution/v1alpha1",
  "request_id": "req-01",
  "reason": "user requested cancellation"
}
```

## 5. Error model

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

## 6. C ABI sketch (proposed, not implemented)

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

## 7. Compatibility matrix

| Contract | Status | Compatibility |
| --- | --- | --- |
| `avant.capabilities/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.plan/v1` | Implemented | Additive fields allowed; major bump for breaking |
| `avant.execution/v1alpha1` | Proposed | May change without notice |
| C ABI | Proposed | `abi_version` + `struct_size` negotiation |

## 8. Security rules for contracts

- Never include provider credentials, access tokens or private keys.
- Secret references are opaque identifiers resolved by the platform.
- Artifact and checkpoint URIs are not authorization grants.
- Logs must redact secret values and personal data.
- A contract does not grant permission to access a device; the platform must grant it.
- Fail closed on unknown required capabilities.
