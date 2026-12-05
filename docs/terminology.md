# Terminology

Precise words are the cheapest defence against unsupported claims. These
definitions are normative for code, documentation and reports.

## Hardware and capacity

**Physical device.** A device the operating system or driver reports as
existing: a CPU package, a GPU, an accelerator. AvanT discovers physical
devices; it never creates them. Identified by `(backend, index)`.

**Capacity.** The resources a physical device actually provides: memory bytes,
compute units, bandwidth. Capacity is measured or queried from the platform,
never estimated from a product name.

**Host memory (RAM).** Memory attached to the CPU, managed by the operating
system. It is not VRAM.

**Device memory (VRAM).** Memory attached to an accelerator and owned by its
driver. It is not RAM, even when the platform supports coherent access.

**Unified / managed memory.** An address range usable from host and device, with
migration or faulting handled by the driver. It is a *memory mode*, not extra
capacity. It can be oversubscribed and then fail at access time, which is why
AvanT tracks it separately.

## Abstractions

**Logical device.** A named quota — memory bytes, compute fraction — over one
physical device, with an isolation level. A logical device is a share of
existing capacity. It is never a new device.

**Quota.** The maximum a logical device may consume from its physical device.
Memory quotas are hard. Compute fractions are hard except for time-sliced
sharing, where overlap is the point.

**Isolation level.** The strength of the guarantee that one workload cannot
disturb another: `none`, `shared_time_sliced`, `shared_sm_percentage`,
`physical_partition`, `exclusive`. See [architecture.md](architecture.md#42-isolation-ladder).

**Memory domain.** The description of an allocation's properties: where it
lives, who can address it, whether it migrates or faults, whether it may be
oversubscribed, whether it is guaranteed zeroed, and which pool it is charged
to.

**Pool.** The accounting unit for memory on one physical device (or the host).
Pools have a hard limit. `sum(charged) <= capacity` always holds for hard pools.

**Backend.** A module that talks to one vendor runtime or API and translates
between AvanT types and vendor types. A backend declares a manifest; it does not
imply capabilities.

**Artifact.** A precompiled unit a backend can load: cubin, PTX, fatbin, SPIR-V,
or a native function pointer. AvanT validates artifacts; it does not compile
them in the first execution milestones.

**OpGraph.** A directed acyclic graph of operations (launch, library call, copy,
memset, barrier) over explicitly owned buffers with explicit dependencies.

**Compute plan.** A validated description of resources and operations, produced
by the planner and executed by the runtime. A plan is validated before any
allocation happens.

## Evidence and status

**Maturity.** How far a capability has progressed: `implemented`, `partial`,
`proposed`, `research`, `not_feasible`. Defined in
[capabilities.md](capabilities.md).

**Availability.** Whether the capability can be used on *this* host right now:
`available`, `degraded`, `unavailable`, `unknown`. Availability is a runtime
observation; maturity is a property of the code.

**Measured.** Obtained from a timer or counter on a named device during a
recorded run. Carries a clock domain and a repetition count.

**Modelled.** Computed from a model and its parameters. Never presented as a
measurement; always labelled.

**Simulated.** Produced by a simulator that does not run on the hardware being
described. Never presented as a measurement.

**Verified fact.** A statement backed by primary documentation or a reproducible
test in this repository, with the source or test named.

**Assumption.** A statement that is plausible but not yet verified. Must be
labelled as such wherever it influences a design decision.

## Words AvanT does not use

| Avoid | Because | Use instead |
| --- | --- | --- |
| "virtual GPU" | Implies new device capacity | "logical device" or "quota" |
| "GPU RAM" | Ambiguous between host and device memory | "host memory" or "device memory" |
| "unlimited memory" | No such thing; oversubscription fails late | "oversubscribable domain with late failure" |
| "guaranteed latency" | Not provided by current platforms | "measured latency under stated conditions" |
| "linear scaling" | Almost never true; needs measurement | "measured scaling for this workload" |
| "supports CUDA" | Too vague to test | name the operation and the API |
