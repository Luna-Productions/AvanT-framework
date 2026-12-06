# AvanT artificial hardware model

**Status:** implemented foundation for CPU-backed artificial devices, profiles and builder
validation, plus the construction engine that compiles `avant.architecture/v1` into
CPU-backed or software-GPU devices. Physical GPU execution, device memory, distributed
devices and Python bindings remain proposed. This document describes what the code actually
does and what it refuses to claim.

## 1. Model boundary

AvanT does not create physical CPUs, GPUs, RAM or VRAM. An artificial device is a
software-defined computational resource that organizes measured capacity behind a logical
interface. Its operations must be backed by a real execution path.

The model keeps these concepts separate:

| Concept | Representation |
| --- | --- |
| Physical capacity | Measured by `hardware` discovery and `avant.fabric/v1` |
| Logical device | `avant.device/v1` entry with `provenance: logical` and a parent mapping |
| Simulated device | `provenance: simulated`, unavailable, declared units/bytes only |
| Reserved capacity | Process-local `ReservationLease` acquired by the runtime |
| Allocated memory | `HostMemoryEngine` allocation with RAII ownership |
| Theoretical capacity | `logical.units` or measured total bytes |
| Effective capacity | `logical.effective_units` or effective available bytes |

No single field combines these values. A client that needs physical capacity must read the
parent mapping and the measured source, not the logical device total.

## 2. Device contract

`avant hardware --json` emits `avant.device/v1`. The important fields are:

```json
{
  "id": "cpu:0",
  "type": "cpu",
  "architecture": "x86_64",
  "backend": "cpu-matmul",
  "provenance": "physical",
  "state": "available",
  "executable": true,
  "parent_id": null,
  "logical": {
    "units": 4,
    "unit": "worker-thread",
    "effective_units": 4,
    "declared_units": 0
  },
  "memory": {
    "total_bytes": 16767213568,
    "available_bytes": 14207901696,
    "domains": ["host_ram"]
  },
  "mappings": [
    {
      "resource": "cpu",
      "domain": "cpu",
      "provenance": "physical",
      "source": "sched_getaffinity",
      "units": 4,
      "bytes": 0
    }
  ],
  "operations": [
    {
      "id": "matmul",
      "category": "tensor",
      "status": "implemented",
      "backend": "cpu-matmul",
      "dtypes": ["uint64"]
    }
  ],
  "limits": {
    "max_effective_units": 4,
    "max_memory_bytes": 14207901696,
    "scope": "process-local"
  },
  "telemetry": {
    "measured": false,
    "detail": "Execution reports carry measured wall/CPU time. No live device telemetry stream is implemented."
  }
}
```

Lifecycle states are `defined`, `configured`, `available`, `reserved`, `busy`, `unavailable`,
`failed` and `retired`. A builder result uses `configured`. Discovery uses `available` for the
CPU and `unavailable` for the GPU. No code claims `reserved` or `busy` until a real reservation
and execution path is attached.

`gpu:0` is always present in the report with zero capacity, `executable: false` and
`state: unavailable`. The `gpu` backend descriptor is unavailable. No CPU fallback is labeled
as GPU acceleration.

### 2.1 Device view of a hardware definition

`avant hardware --spec FILE|-` applies an `avant.hardware/v1` definition and emits the resulting
`avant.device/v1` view. A bounded logical CPU slice is `provenance: logical`, executable through
`cpu-matmul`, and carries no host-memory capacity of its own. A simulated accelerator is
`provenance: simulated`, unavailable and not executable. A host-memory slice appears as its own
memory domain.

## 3. Memory domains

`avant.device/v1` reports memory domains separately from devices:

- `host_ram` is available and backed by `HostMemoryEngine`.
- `pinned_host`, `device_memory`, `unified_memory` and `peer_memory` are unavailable with zero
  capacity.
- `remote_memory` is a non-local contract boundary; no transport or address space exists.

A domain descriptor carries `provenance`, `available`, `local`, measured bytes, declared bytes,
allocator name and owning device. Host RAM is never copied into `device_memory` or `vram`.

## 4. Operations

The operation registry lives in `scheduler` and is exposed through `avant.device/v1`:

| Operation group | Status | Backend | Examples |
| --- | --- | --- | --- |
| Matrix | implemented | `cpu-matmul`, `cpu-kernel` | `matmul` |
| Element-wise | implemented | `cpu-kernel` | `add`, `subtract`, `multiply`, `divide` |
| Activation | implemented | `cpu-kernel` | `relu`, `sigmoid`, `tanh`, `gelu` |
| Reduction | implemented | `cpu-kernel` | `reduce_sum`, `reduce_mean`, `reduce_max`, `softmax` |
| Transform | implemented | `cpu-kernel` | `scale`, `transpose`, `reshape` |
| Attention and normalization | implemented | `cpu-kernel` | `attention`, `layer_norm` |

`avant hardware operations --json` is the authoritative list. `avant plan --operation ID` and
`avant hardware build --operation ID` reject unknown operations. A workload must also declare
the operation. `cpu-matmul` declares `matmul`; `cpu-tensor` declares the tensor operation set.

## 5. Hardware profiles

`avant hardware profiles --json` emits `avant.profile/v1`. Profiles describe desired
configurations, not physical promises.

| Profile | Category | CPU | RAM | GPU | VRAM | Accelerator | Current result |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `general` | `general_compute` | 1 | 1 GiB | 0 | 0 | not required | feasible on CPU |
| `inference` | `inference` | 2 | 2 GiB | 0 | 0 | not required | feasible on CPU; no GPU claim |
| `training` | `training` | 4 | 8 GiB | 1 | 16 GiB | required | rejected; no GPU/VRAM backend |
| `fine-tuning` | `fine_tuning` | 4 | 16 GiB | 1 | 24 GiB | required | rejected; no GPU/VRAM backend |

Profiles do not modify weights and do not perform fine-tuning. They configure the computational
infrastructure that a workload would use.

## 6. Builder

`avant hardware build --profile ID` emits `avant.build/v1`. `--profile-file FILE|-` reads a
custom declarative `avant.profile/v1` document instead of a built-in profile. The builder:

1. Resolves the profile or rejects an unknown profile with exit `64`.
2. Applies optional `--cpu-cores`, `--ram-gb`/`--ram-mb`, `--gpu-count`,
   `--vram-gb`/`--vram-mb`, `--operation` and `--dtype` overrides.
3. Rejects any request for a GPU or VRAM when no GPU backend exists.
4. Rejects accelerator-required profiles until a real GPU backend exists.
5. Rejects operations that are not executable and dtypes that no executable operation supports.
6. Checks CPU and host-memory requests against measured effective capacity.
7. Returns a configuration with `cpu:0` in `configured` state, or an infeasible result with
   reasons. It never returns a fake GPU or a reservation.

A successful result is not a reservation. `selected_device` and `selected_backend` describe the
validated execution path. The runtime still revalidates and acquires a process-local reservation
before executing.

## 7. Scheduler integration

`avant plan` now accepts `--operation`. The planner checks:

- the workload is registered;
- the framework adapter is implemented;
- the operation is registered and executable;
- the workload declares the operation;
- the workload memory domain is implemented;
- GPU/VRAM requests have a real backend;
- CPU and host-memory requests fit the effective snapshot.

An unknown operation produces `feasible: false` with an explicit reason. A GPU request is never
silently mapped to CPU.

## 8. Runtime identity

`avant.execution/v1` now reports `device_id`, `backend` and `provenance`. CPU execution reports
`cpu:0`, `cpu-matmul` and `physical`. This is an identity claim about the existing CPU path, not a
new execution engine.

## 9. Independent contract consumption

The new contracts are additive:

- `avant.capabilities/v1` is unchanged.
- `avant.fabric/v1` remains compatible; existing consumers can ignore new fields.
- `avant.plan/v1` adds `request.operation` and keeps existing fields.
- `avant.execution/v1` adds device/backend/provenance fields.
- `avant.device/v1`, `avant.profile/v1` and `avant.build/v1` are new.

Any external tool can inspect `avant hardware --json` and `avant hardware profiles --json`
without linking AvanT. No external platform or control plane is required.

## 10. Current limitations and next phases

Implemented now:

- measured CPU-backed artificial device;
- explicit unavailable GPU device and memory domains;
- operation registry backed by the implemented CPU tensor kernels;
- `avant::compute` workload graphs with element-wise, reduction, transform,
  normalization and attention kernels;
- four profiles and CPU-valid builder;
- operation-aware planner;
- CLI inspection and JSON contracts;
- construction engine with `avant.architecture/v1`, `avant.compiled/v1`, device registration
  and execution validation;
- workload-node unit and memory-space affinity with measured, verified host copies across
  declared interconnects;
- CPU-backed software GPU with explicit `software_emulation: true`;
- experimental Architectural Evolution Engine with rule-based candidates, real measured
  execution, bottleneck reporting and recommendation (`avant.evolution/v1`);
- tests for device validation, profiles, builder rejection, construction, real execution,
  memory limits, timeout cleanup, serialization, evolution and CLI behavior.

Not implemented:

- CUDA, HIP, Vulkan or SYCL discovery or execution;
- device VRAM, pinned or peer allocators; unified memory is host-backed only;
- model weight loading, training loops or autograd;
- live device telemetry;
- machine-wide or distributed reservations;
- distributed resource discovery, transport, partitioning or failure handling;
- Python bindings (pybind11 is optional future work; CLI/JSON remain the stable interface).

The next implementation phases should add model weight loading and training loops, a
topology-aware multi-node capacity fabric, and a physical GPU backend behind the
`ExecutionBackend` interface with hardware-gated correctness tests and a separate
device-memory allocator. Do not add a GPU to the available list until it discovers and executes
a test operation. See [construction-engine.md](construction-engine.md),
[evolution-engine.md](evolution-engine.md) and
[artificial-computing-architecture.md](artificial-computing-architecture.md).
