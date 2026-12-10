# 0004 — Process-local reservations first

**Status:** accepted.

## Context

The first execution runtime is a single process invoked by a host application or another
host process.
A shared reservation service would require a daemon, IPC, authentication and failure recovery.
Without one, concurrent executions in the same process can still conflict over CPU and memory.

## Decision

Implement `ReservationBook::process_wide()` as a process-local conflict domain with RAII leases.
Every report names the scope as `process-local`. The planner remains advisory and creates no
lease.

## Consequences

- Concurrent executions in one process cannot over-reserve effective capacity.
- A separate process is outside the conflict domain. The scope must never be described as
  machine-wide or distributed.
- A future node daemon can provide the authoritative shared service without changing the
  execution report's additive fields.
