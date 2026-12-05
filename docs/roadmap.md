# Roadmap

Milestones are ordered by dependency, not by appeal. Each one has exit criteria
that can be checked by someone who did not write the code. A milestone is not
"done" because the code compiles; it is done when the criteria hold and the
capability ledger reflects them.

## M0 — Foundation (complete, 0.1.0)

Delivered in this repository:

- C++23 + CMake build with warnings as errors, sanitizer presets, CI matrix.
- `core`: errors, version, capability ledger, report serialization.
- `compute`: device model, quota validation, Linux host probe.
- `backends`: CUDA driver API, HIP runtime and Vulkan loader discovery through
  `dlopen`, with no SDK link dependency.
- `runtime`: session lifecycle.
- `avant_probe`: text and JSON inventory.
- Tests, capability ledger, architecture and design documents.

Exit criteria: met. `ctest` passes on GCC and Clang, ASan clean, JSON schema
validated end to end, and every `implemented` capability names a test.

## M1 — Verified inventory and CPU execution baseline

### M1a — Discovery (complete)

Host inventory, CUDA/HIP/Vulkan discovery, quota validation, report schema v1.

### M1b — CPU execution and first accounting (next)

Goals:

- A CPU execution backend that runs a real kernel with explicit buffers.
- Host memory pools with a hard limit and per-allocation accounting.
- A minimal placement path for a single device with several quotas.
- Measurements from the host clock, labelled `host_timer`.

Deliverables:

- `compute/cpu/`: worker pool with explicit worker count, work-stealing queue,
  no implicit oversubscription.
- `memory/`: host pool, size classes, alignment, accounting, `resource_exhausted`
  on limit.
- `runtime/`: `OpGraph` execution for CPU kernels (function-pointer artifacts).
- `examples/`: SAXPY and a small reduction on CPU with accounting output.
- Tests: accounting reconciliation, OOM path, deterministic results, leak check
  under ASan.

Exit criteria: see [milestone-1.md](milestone-1.md).

Explicitly excluded: GPU execution, preemption, multi-node, declarative config.

## M2 — Memory subsystem and scheduling

Goals:

- Pools for host pinned memory and the first device memory path.
- Scheduler v0: admission control, best-fit placement across logical devices,
  FIFO within priority class.
- Rejection semantics for isolation and capacity mismatches, with tests.

Exit criteria:

- Two logical CPU quotas on one host; work is placed by quota, and a plan that
  exceeds a quota is rejected with `resource_exhausted`.
- A plan requiring `physical_partition` on a device that offers only
  `shared_sm_percentage` is rejected with `not_supported`.
- Fragmentation and free-space reporting are exposed and tested.

## M3 — GPU execution

Goals:

- CUDA backend: allocation, host/device copy, kernel launch from cubin/PTX,
  stream synchronization, device memory accounting.
- HIP backend: same surface, version-gated at runtime.
- Artifact validation: reject artifacts whose architecture or features do not
  match the device before launch.
- Isolation detection: MIG instances and MPS state where observable.

Exit criteria:

- Vector add on a CUDA device matches a CPU reference within a stated
  tolerance.
- Reported allocations reconcile with `nvidia-smi` (or `rocm-smi`) within a
  stated margin, including pool overhead.
- An artifact built for the wrong architecture is rejected with a clear error
  rather than a driver failure.
- If MIG hardware is available, partition geometry is reported and a logical
  device can reference one GPU instance.

## M4 — Profiler, planner and declarative configuration

Goals:

- Telemetry: events with provenance (`host_timer`, `device_timer`,
  `hardware_counter`, `driver_query`), clock-domain labels, repetition and
  dispersion.
- Advisor: bottleneck classification with a documented model. Stays `research`
  until a model is validated against measurements.
- Planner: declarative configuration (builder API first, external file later)
  producing a validated `ComputePlan`.
- Interference benchmark across isolation levels.

Exit criteria:

- A report distinguishes measured from modelled values and never aggregates
  them.
- A configuration that does not fit the host is rejected before any allocation,
  with a message naming the constraint.
- Repeated runs of the same workload on the same device report dispersion, not
  a single number.

## M5 — Distributed research

Only after single-node behaviour is measured and stable.

Questions to answer before design:

- Transport abstraction: NVLink, InfiniLink, RDMA, MPI — which layer does AvanT
  own?
- Does AvanT schedule across nodes, or describe a node-local configuration that
  an external orchestrator schedules?
- How is failure handled when one node disappears mid-collective?

No code is planned for M5 until these have written answers.

## Standing work (every milestone)

- Update the capability ledger and `docs/capabilities.md` in the same change as
  the code.
- Keep the report schema versioned; bump it when a field changes meaning.
- Keep CI green on GCC and Clang, Debug and Release, ASan and TSan.
- Record decisions that are not obvious as ADRs.
