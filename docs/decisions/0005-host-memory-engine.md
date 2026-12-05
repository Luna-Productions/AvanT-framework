# 0005 — One host-memory accounting path

**Status:** accepted.

## Context

The first CPU runtime used `std::vector` for three matrices and reported only an estimate. That
made memory accounting separate from allocation and left no reusable engine for later backends.

## Decision

Introduce `HostMemoryEngine` and move-only `HostAllocation` with aligned host allocation,
overflow-safe limits, current/peak accounting and RAII release. The CPU runtime allocates through
this engine. Device, pinned, unified and peer domains remain unavailable until a real backend
implements allocation, accounting and tests.

## Consequences

- Host allocation cannot escape the engine's accounting.
- Failure, cancellation and timeout paths release allocations through destructors.
- Host RAM is never used to emulate device memory.
- A GPU backend must implement its own domain rather than reusing the host allocator as a fake.
