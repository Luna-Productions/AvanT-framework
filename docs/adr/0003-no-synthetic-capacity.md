# ADR-0003: No synthetic capacity; logical devices are validated quotas

- Status: accepted
- Date: 2026-12-05
- Deciders: Neko AI

## Context

The project brief is explicit: AvanT must not claim to create physical CPUs,
GPUs, RAM or VRAM. It must configure and allocate existing resources.

The temptation is real. A "logical GPU" that appears to add devices is easy to
draw and easy to sell, and it is wrong in ways that only surface under load:
memory that does not exist, bandwidth that cannot be delivered, isolation that
was never provided. Users discover the problem when their job fails at 3 a.m.

There is a legitimate version of the idea: one physical GPU can host several
workloads with explicit memory and compute shares. That is what MIG and MPS do,
with different guarantees. AvanT can expose and validate those shares, but it
must not present them as new hardware.

## Decision

1. **A `LogicalDevice` is a quota over exactly one `PhysicalDevice`:**
   `{name, backend, physical_index, quota{memory_bytes, compute_fraction}, isolation}`.
2. **The catalog validates before accepting:**
   - physical device exists; name unique;
   - memory quota > 0 and committed memory + quota <= device capacity (memory
     is never oversubscribed);
   - compute fraction in (0, 1], and the sum over a device <= 1.0 unless the
     device is `shared_time_sliced`, where overlap is the stated semantics;
   - requested isolation must be covered by the device's `max_isolation`.
3. **Reject rather than degrade.** A request for `physical_partition` on a
   device that offers only `shared_sm_percentage` returns `not_supported`. It is
   never silently satisfied with a weaker guarantee.
4. **The isolation ladder is derived from vendor documentation**, not invented:
   `none < shared_time_sliced < shared_sm_percentage < physical_partition <
   exclusive`.
5. **Reports include a `boundaries` array** stating that logical devices are
   quotas and that AvanT does not create capacity.

## Consequences

Positive:

- The central claim of the project is executable and testable.
- Users get a clear error instead of a slow, unexplained failure.
- The model maps onto real mechanisms (MIG, MPS, exclusive reservation) without
  overstating any of them.

Negative:

- Some configurations users ask for are impossible and will be rejected. That
  is the point, but it needs good error messages.
- Time-sliced compute overcommit is allowed while memory overcommit is not;
  this asymmetry must be documented and explained (memory exhaustion is fatal,
  time slicing only degrades latency).
- The catalog is a single point of policy. It must stay small and well tested.

## Alternatives considered

| Alternative | Rejected because |
| --- | --- |
| Virtual GPU abstraction with emulated memory | Claims capacity that does not exist; fails unpredictably |
| Allow memory overcommit with a warning | Violates explicit accounting; failure happens far from the cause |
| Best-effort isolation substitution | Turns a guarantee into a guess; users cannot reason about interference |
| No logical devices; raw physical only | Loses the ability to express and enforce shares, which is the product's purpose |

## Follow-up

- Add per-device `supported_isolation` discovery (MIG geometry, MPS state) at M3
  so `max_isolation` reflects the current configuration, not just the hardware
  family.
- Extend `DeviceQuota` with bandwidth shares only when a platform provides a
  measurable mechanism for them.
