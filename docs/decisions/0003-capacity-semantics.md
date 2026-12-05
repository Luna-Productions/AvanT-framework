# ADR 0003: Capacity semantics

- **Status:** accepted
- **Date:** 2026-12-05

## Context

The project vision includes configuring and optimizing compute architectures. There is a risk
of implying that software can create physical compute capacity, or that host RAM can substitute
for VRAM. Such claims would be technically false and dangerous for users.

## Decision

AvanT reports only measured physical capacity, explicitly tagged virtual capacity, or explicitly
tagged simulated capacity. It does not create physical capacity. Host RAM and device memory are
separate domains. A logical device must reference its physical source and must not increase the
sum of physical capacity.

## Consequences

- Capability reports include limitations and provenance.
- A GPU request fails closed when no GPU backend exists.
- MIG/vGPU instances are bounded by the physical device.
- Simulated results cannot satisfy physical requests.
- Some workloads will be rejected rather than silently degraded.
- The model is more verbose, but auditable.

## Alternatives considered

- Treat unified memory as general VRAM: rejected; it changes semantics and performance.
- Transparent oversubscription: rejected as a default; it hides OOM and performance cliffs.
- Report logical devices as independent physical devices: rejected; it inflates capacity.
