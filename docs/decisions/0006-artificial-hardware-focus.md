# ADR 0006: Artificial-hardware focus and external-platform boundary

- **Status:** accepted
- **Date:** 2026-12-05

## Context

AvanT's mission is to construct, compose, compile, execute, measure, validate and evolve
artificial computational architectures. Earlier plans also described a ZipCloud integration and
cloud control-plane responsibilities. Those plans no longer match the project's priorities.

ZipCloud development is on hold. AvanT must remain independently usable and must not acquire
cloud-provider responsibilities by inertia.

## Decision

1. AvanT is the primary development priority. Active work focuses on artificial CPUs, GPUs,
   memory systems, processing units, interconnects, construction, execution and evolution.
2. ZipCloud is on hold, not deleted. Its repository and existing code are left untouched. No new
   ZipCloud features are developed here, and AvanT does not depend on ZipCloud or any external
   control plane.
3. AvanT is not a cloud provider, IaaS platform, virtual-machine rental service, hosting
   platform or cloud control plane. It does not own provisioning, identity, tenancy, billing,
   quotas, storage services or network policy.
4. Existing resource management, execution, memory, device-registration and distributed
   primitives are retained. They are relevant to artificial hardware construction and are not
   removed merely because they once appeared in cloud plans.
5. Distributed and multi-host work remains in scope only as artificial-hardware construction
   and execution. Capacity and performance claims must stay measured or explicitly declared.
6. External systems may consume AvanT's versioned JSON contracts from outside the repository.
   That is a consumer relationship, not a source of platform-specific responsibilities.

## Consequences

- ZipCloud integration material is historical and on hold, not part of the AvanT 1.0 roadmap.
- Roadmap phases must not promise cloud provisioning, tenancy, billing or hosting.
- Documentation must keep the boundary between software-defined artificial hardware and
  physical hardware technically honest.
- Resource reservations, device registration and distributed primitives remain available for
  artificial-hardware work.
