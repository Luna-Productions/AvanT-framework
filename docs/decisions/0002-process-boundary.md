# ADR 0002: Process boundary for ZipCloud integration (historical, on hold)

- **Status:** superseded by [ADR 0007](0007-ahrn-engine-and-c-abi.md) for the
  AvanT–Angius boundary; retained for historical context
- **Date:** 2026-12-05

> ZipCloud development is paused. This decision does not define AvanT's mission or 1.0 scope.
> Active work follows [ADR 0006](0006-artificial-hardware-focus.md).

## Context

ZipCloud's control plane is C# (.NET 8). AvanT is C++. The integration could use:

1. an in-process C ABI via P/Invoke;
2. a native C++ library linked into the control plane;
3. a short-lived local CLI/agent process;
4. a long-lived local daemon over a Unix domain socket;
5. a network service.

The control plane handles multi-tenant identities and provider credentials. AvanT will execute
workloads that may be untrusted. A crash or memory corruption in a native library must not take
down the control plane.

## Decision

Use a versioned local CLI/agent process for the first integration, then a local UDS daemon for
multi-job execution. Reserve the C ABI for trusted native hosts. Do not use an in-process native
library in the ZipCloud control plane. Do not expose a network service until distributed
execution is in scope.

## Consequences

- Process startup and JSON serialization overhead; acceptable for planning and long workloads.
- Clear crash and privilege boundary.
- Language-neutral contract.
- Requires a packaging and lifecycle story for the agent.
- The C ABI remains a separate, optional surface.

## Alternatives considered

- P/Invoke: rejected for isolation, ABI and crash-containment reasons.
- Network service: deferred; operational and security cost is not justified for single-node
  planning.
