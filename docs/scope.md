# Scope and boundaries

## 1. Problem statement

AI workloads are usually written against a fixed picture of the machine: one
GPU type, one memory hierarchy, one process per device. When the machine
changes, or when several workloads must share it, the configuration logic lives
in scripts, environment variables and ad-hoc code that nobody can audit.

AvanT's scope is the layer between "here is the hardware I actually have" and
"here is the work I want to run":

- discover hardware and drivers, and report what is really available;
- describe allocations as explicit quotas with explicit isolation guarantees;
- place work on resources with admission control that refuses impossible
  requests;
- measure what happened, and label how it was measured.

## 2. In scope

| Area | Description |
| --- | --- |
| Hardware inventory | CPU topology, memory, accelerators, driver versions, feature exposure |
| Resource modelling | physical devices, logical devices, quotas, isolation levels, memory domains |
| Allocation accounting | per-device memory and compute accounting with hard limits |
| Execution orchestration | plan validation, dispatch to backends, explicit data movement |
| Scheduling | admission control and placement across discovered resources |
| Measurement | timings and counters with provenance, plus workload profiling |
| Declarative configuration | describe a compute configuration, validate before allocating |
| Extensibility | backend registration for new hardware without changing the core |

## 3. Out of scope (permanent)

| Item | Reason |
| --- | --- |
| Creating physical CPUs, GPUs, RAM or VRAM | Not a software capability. Emulation is a different product with different semantics. |
| Presenting logical devices as additional hardware | Misleading; the project's core promise is explicit accounting |
| Reporting RAM as VRAM | Incorrect; different capacity, bandwidth and failure modes |
| Presenting simulated performance as measured | Makes benchmarks meaningless |
| A general tensor compiler | Owned by TVM, IREE, MLIR and vendor toolchains; AvanT integrates instead |
| A hypervisor or VMM | Requires kernel-level work and a different security model |
| Replacing Slurm/Kubernetes | AvanT should run under existing orchestrators, not compete with them |

## 4. Out of scope for now (revisit later)

| Item | Revisit when |
| --- | --- |
| Multi-node / distributed execution | Single-node execution, accounting and profiling are measured and stable (M5+) |
| Preemption and migration | Platforms expose a reliable mechanism AvanT can use |
| Windows and macOS parity | Linux behaviour is complete and tested |
| A stable C ABI for plugins | The backend interface has survived two real backends |
| Automatic kernel generation | Tier-3 compiler integration proves necessary |
| GUI or web console | A stable CLI and report schema exist first |

## 5. Boundaries with adjacent projects

### ZipCloud

ZipCloud provisions machines. AvanT configures compute inside a machine. AvanT
must run with no ZipCloud present; a ZipCloud integration would be one backend
that supplies a machine description and a connection, never a dependency of the
core.

### Neko AI models

Neko AI's own models are useful real workloads for profiling and for validating
the planner. They are test inputs, not the design target. Nothing in the core
API may assume a specific model architecture, tensor layout or tokenizer.

### Vendor toolchains (CUDA, ROCm, oneAPI, Vulkan SDK)

AvanT consumes their artifacts and queries their drivers. It does not ship,
bundle or reimplement them. Licensing constraints for each are tracked in
[licensing.md](licensing.md).

### Orchestrators (Slurm, Kubernetes)

AvanT is a library and a CLI that run inside an allocation. It does not
allocate nodes, and it treats the container or job's device visibility as the
outer boundary of what it may use.

## 6. Success criteria for the project

AvanT is useful when a developer can:

1. Run `avant_probe` on an unfamiliar machine and get an accurate inventory
   with no false positives.
2. Describe a compute configuration, have it validated against real capacity,
   and get a clear rejection when it does not fit.
3. Run a workload on that configuration and get per-allocation accounting that
   reconciles with the operating system and driver.
4. Read a measurement and know whether it was measured or modelled, on which
   device, and under which isolation level.
