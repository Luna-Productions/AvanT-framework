# AHNR engine

**Status:** implemented for CPU-backed machines and host-backed software GPUs.
Physical GPU, device-memory allocation, storage backing and remote memory are
unavailable and rejected explicitly.

## 1. Purpose

The `ahr` module turns an `avant.ahr/v1` document into a validated,
executable artificial machine. It separates four capacity concepts and reuses
the existing construction compiler for execution.

## 2. Machine document

```json
{
  "schema": "avant.ahr/v1",
  "id": "ahr:cpu-small",
  "kind": "cpu",
  "backend": "auto",
  "workload": "general",
  "scheduling": {"policy": "fifo", "isolation": "process-local"},
  "overcommit": {"mode": "reject", "max_ratio": 1.0},
  "cpu": {
    "units": [
      {
        "id": "cpu:0",
        "kind": "matrix",
        "vcpus": 8,
        "threads": 2,
        "operations": ["matmul"],
        "dtypes": ["uint64"],
        "memory_bytes": 0
      }
    ]
  },
  "memory": {
    "spaces": [
      {
        "id": "ram:0",
        "domain": "host_ram",
        "bytes": 67108864,
        "alignment": 64,
        "local": true,
        "provenance": "declared"
      }
    ]
  },
  "gpu": {
    "enabled": false,
    "id": "gpu:0",
    "backend": "software",
    "vram_bytes": 0,
    "compute_units": 1,
    "threads": 1,
    "operations": ["matmul"],
    "dtypes": ["uint64"]
  },
  "storage": [
    {
      "id": "disk:0",
      "kind": "nvme",
      "bytes": 1073741824,
      "backing": "none",
      "required": false
    }
  ],
  "interconnects": [],
  "queues": []
}
```

### Fields

| Field | Meaning |
| --- | --- |
| `id` | Stable machine identity |
| `kind` | `cpu`, `software_gpu`, `heterogeneous`; `gpu` is rejected as a physical request |
| `backend` | `auto`, `cpu-kernel`, `cpu-matmul` or `cpu` |
| `scheduling.policy` | `fifo` only |
| `scheduling.isolation` | `process-local` only |
| `overcommit.mode` | `reject` (default) or `allow` |
| `overcommit.max_ratio` | Maximum configured/backing ratio when overcommit is allowed |
| `cpu.units[].vcpus` | Guest-visible virtual processors; artificial capacity |
| `cpu.units[].threads` | Requested execution worker threads; backing is capped |
| `memory.spaces[]` | Host-backed memory domains; `provenance` is `declared`, `software` or `emulated` |
| `gpu` | Software GPU configuration; physical backends are rejected |
| `storage` | Declarative storage profiles; no allocator is implemented |
| `interconnects` | Host-memcpy links; generated when omitted |
| `queues` | FIFO queues; one queue is generated when omitted |

When `interconnects` is omitted, the engine creates a host-memcpy link from every
processing unit to every memory space. When `queues` is omitted, it creates
`queue:0` with depth 1.

## 3. Capacity model

The validation report keeps capacity, execution and overcommit sections separate:

```json
{
  "schema": "avant.ahr-capacity/v1",
  "host": {
    "logical_cores": 8,
    "affinity_cores": 8,
    "effective_cores": 8.0,
    "memory_total_bytes": 17179869184,
    "memory_available_bytes": 12884901888
  },
  "artificial": {
    "vcpus": 64,
    "requested_worker_threads": 4,
    "memory_bytes": 1099511627776,
    "vram_bytes": 0,
    "storage_bytes": 0
  },
  "backed": {
    "worker_threads": 4,
    "memory_bytes": 12884901888,
    "vram_bytes": 0,
    "allocated_memory_bytes": 0,
    "available_memory_bytes": 12884901888
  },
  "unavailable": {
    "worker_threads": 0,
    "memory_bytes": 1086626725888,
    "vram_bytes": 0,
    "storage_bytes": 0
  },
  "execution": {
    "backend": "cpu-kernel",
    "execution_class": "cpu",
    "available": true,
    "software_emulation": false
  },
  "overcommit": {
    "enabled": true,
    "mode": "allow",
    "max_ratio": 1000000.0
  }
}
```

- `host` is measured.
- `artificial` is what the machine presents to a guest or caller.
- `backed` is what actually supports it.
- `backed.allocated_memory_bytes` is persistent memory held by the built
  machine. Building a machine does not reserve host memory, so it starts at 0;
  execution allocates temporary tensors and reports their peak separately.
- `backed.available_memory_bytes` is backed minus allocated.
- `unavailable` is configured minus backed.
- `execution` names the real backend and whether it is software emulation.

Execution reports `avant.workload-execution/v1` or `avant.execution/v1` with
measured `working_set_bytes`, `peak_rss_bytes` (Linux; `0` when unmeasurable),
`thread_utilization_percent`, `memory_domain`, and the reservation state. The
tensor-graph path does not acquire a host reservation, so it reports
`reservation.acquired: false` and an advisory warning. It never reports an
unmeasured allocation as a reservation.

The engine uses the effective CPU capacity, not the host's logical core count,
to bound worker threads. A zero or unknown effective CPU quota is rejected with
`host.cpu_unknown`; a fractional quota below one core permits one worker thread
and reports the fraction separately.

## 4. Validation rules

The engine rejects a machine when:

- the schema is not `avant.ahr/v1`;
- a CPU unit kind, operation or dtype is unknown;
- a memory domain has no allocator;
- a memory space is non-local, has an invalid alignment, or claims `measured` provenance;
- configured memory exceeds backing and overcommit is not explicitly allowed;
- configured memory exceeds the overcommit ratio;
- a physical GPU backend is requested;
- a required storage device has no backing;
- an interconnect mechanism, synchronization mode or endpoint is unsupported;
- a queue policy is not `fifo`;
- scheduling or isolation is not implemented;
- the measured host cannot back the requested worker threads;
- the measured effective CPU capacity is zero or unknown.

A rejected build still returns a full report with error codes and capacity
accounting.

## 5. Software GPU

A software GPU compiles into a tensor processing unit with
`provenance = software` and `software_emulation = true`. Its VRAM is a
host-backed memory space named `<gpu-id>:vram`. It is reported in
`artificial.vram_bytes` and `backed.vram_bytes`, and every report states that it
is not physical device memory.

A request for `"backend": "cuda"`, `"hip"`, `"vulkan"`, `"sycl"` or any other
physical GPU backend is rejected. AvanT does not silently map it onto the CPU.

## 6. Storage

Storage entries are declarative metadata. `backing: "none"` produces a warning
and `unavailable.storage_bytes`. `required: true` or any non-`none` backing is
rejected because no storage allocator is implemented.

## 7. Language use

C++:

```cpp
#include "avant/ahr/machine.hpp"

auto spec = avant::ahr::parse_machine_spec(document);
if (!spec.ok()) { /* handle parse error */ }
auto build = avant::ahr::build_machine(spec.value());
if (!build.ok() || !build.value().accepted) { /* inspect validation */ }
avant::DeviceExecutionRequest request;
request.matrix_size = 32;
auto report = avant::ahr::execute_machine(build.value(), request);
```

Python:

```python
import avant

spec = avant.parse_ahr_machine(document)
build = avant.build_ahr_machine(spec)
assert build.accepted
report = avant.execute_ahr_machine(build, "matmul", "uint64", 32, 1, 0)
print(report.wall_time_us)
```

TypeScript:

```ts
const engine = AvantEngine.create();
const build = engine.buildAhr(document);
if (build.machine) {
  console.log(build.machine.execute('matmul', 'uint64', 32, 1, 0));
}
```

Rust:

```rust
let engine = avant::Engine::new()?;
let build = engine.build_ahr(document)?;
if let Some(machine) = build.machine {
    println!("{}", machine.execute("matmul", "uint64", 32, 1, 0)?);
}
```

C#:

```csharp
using var engine = AvantEngine.Create();
var build = engine.BuildAhr(document);
if (build.Machine is { } machine)
{
    using (machine)
    {
        Console.WriteLine(machine.Execute("matmul", "uint64", 32, 1, 0));
    }
}
```

See [bindings/README.md](../bindings/README.md) for library discovery and
ownership rules.

## 8. Unsupported capabilities

- Physical GPU, CUDA, HIP, Vulkan and SYCL execution.
- Device-memory, pinned-memory and peer-memory allocators.
- Storage allocation and file-backed devices.
- Remote or non-local interconnects.
- Asynchronous queues and multi-tenant scheduling.
- Distributed capacity and multi-node machines.
