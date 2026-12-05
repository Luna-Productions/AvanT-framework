# Artificial compute fabric

**Status:** implemented in 0.3.0 as a read-only, measured contract. It does not reserve,
allocate or execute distributed work.

## 1. What the fabric is

The fabric is AvanT's logical view of the physical capacity available on one host. It answers:

- which AI compute pools can be scheduled;
- which physical source backs each pool;
- which memory domains exist;
- which workloads and framework adapters are actually implemented;
- which capabilities are missing.

It is not a second computer. A logical pool is a scheduling and accounting view over measured
physical capacity. A pool cannot add CPUs, GPUs, RAM or VRAM.

## 2. Contract

`avant fabric --json` emits `avant.fabric/v1`.

```json
{
  "schema": "avant.fabric/v1",
  "generated_at": "2026-12-05T18:00:00Z",
  "host": { "os": "linux", "architecture": "x86_64" },
  "cpu": {
    "logical_cores": 8,
    "host_memory": { "total_bytes": 34359738368, "available_bytes": 17179869184 }
  },
  "compute_pools": [
    {
      "id": "cpu-ai",
      "kind": "ai-compute",
      "unit": "worker-thread",
      "backend": "cpu-matmul",
      "source": "physical",
      "physical_source": "cpu",
      "total_units": 8,
      "available_units": 8,
      "available": true,
      "workloads": ["cpu-matmul"],
      "framework_adapters": ["native-cli"],
      "detail": "Logical AI compute over measured host CPU."
    },
    {
      "id": "accelerator-ai",
      "kind": "ai-compute",
      "unit": "accelerator",
      "backend": "",
      "source": "physical",
      "physical_source": "accelerator",
      "total_units": 0,
      "available_units": 0,
      "available": false,
      "workloads": [],
      "framework_adapters": [],
      "detail": "No GPU or accelerator backend is compiled in this build."
    }
  ],
  "memory_pools": [
    {
      "id": "host-ai-memory",
      "domain": "host_ram",
      "source": "physical",
      "total_bytes": 34359738368,
      "available_bytes": 17179869184,
      "available": true,
      "virtualized": false,
      "detail": "Host-backed memory, not device VRAM."
    },
    {
      "id": "device-ai-memory",
      "domain": "device_memory",
      "source": "physical",
      "total_bytes": 0,
      "available_bytes": 0,
      "available": false,
      "virtualized": false,
      "detail": "No accelerator device-memory backend is available."
    }
  ],
  "framework_adapters": [
    { "id": "native-cli", "status": "implemented", "detail": "Versioned JSON contracts." },
    { "id": "pytorch", "status": "proposed", "detail": "No torch.cuda compatibility is claimed." }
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
  "limitations": ["..."]
}
```

## 3. Field rules

| Field | Rule |
| --- | --- |
| `schema` | Must be `avant.fabric/v1`. |
| `generated_at` | UTC RFC 3339 snapshot timestamp. |
| `compute_pools[].source` | `physical`, `virtualized` or `simulated`; no hidden source. |
| `compute_pools[].physical_source` | The measured domain the pool draws from. |
| `compute_pools[].total_units` | Logical units derived from measured capacity. |
| `compute_pools[].available_units` | Snapshot; not a reservation. |
| `memory_pools[].domain` | `host_ram`, `device_memory`, `pinned`, `unified` or `peer`. |
| `memory_pools[].virtualized` | True only when a real virtualization layer backs the pool. |
| `framework_adapters[].status` | `implemented`, `proposed`, `experimental` or `blocked`. |
| `capabilities.*` | False until the feature is implemented and tested. |
| `limitations` | Required; must name every material boundary. |

## 4. Current semantics

### CPU AI pool

`cpu-ai` exposes `worker-thread` units equal to the measured logical CPU count. One unit is one
worker thread, not a FLOP guarantee. The pool is backed by the CPU backend and only lists the
`cpu-matmul` workload.

### Accelerator pool

`accelerator-ai` is present with zero capacity and `available: false` because no GPU backend is
compiled. It is not omitted, so clients can distinguish "no backend" from "backend present but
busy".

### Host AI memory

`host-ai-memory` names the `host_ram` domain. It is host-backed memory, never VRAM. A future
unified-memory backend must still name the physical domain and transfer policy.

### Device memory

`device-ai-memory` is zero and unavailable. Host RAM is never substituted for it.

## 5. How clients should use it

1. Read the fabric before accepting a resource request.
2. Treat `available_units` and `available_bytes` as a snapshot.
3. Reject requests that need an unavailable pool.
4. Do not map an artificial accelerator request to the CPU pool.
5. Do not present a logical pool as additional physical capacity.
6. Pin the schema major version and ignore unknown additive fields.

## 6. Limits

- No reservation lease or capacity locking.
- No cancellation or timeout.
- No multi-node fabric, topology or transport.
- No GPU, device-memory, profiler or framework adapter beyond the native CLI.
- No performance estimate; units are scheduling units, not measured throughput.
