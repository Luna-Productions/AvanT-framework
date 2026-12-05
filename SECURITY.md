# Security policy

## Reporting a vulnerability

Do not open a public issue for a security vulnerability. Use the repository's private
security advisory feature on GitHub, or contact the maintainers through the repository owner.

Include:

- affected version or commit;
- platform and toolchain;
- a minimal reproduction;
- impact assessment;
- any suggested mitigation.

## Security model

AvanT is a compute framework, not a cloud identity or tenancy system. The platform that embeds
AvanT is responsible for authentication, authorization, tenant boundaries, network policy,
storage access, secrets and audit.

AvanT must:

- run as an unprivileged process when executing workloads;
- receive only the device and file access granted by the platform;
- never receive cloud provider credentials;
- never execute untrusted workloads in its control process;
- verify artifact digests before execution;
- keep any local daemon UDS-only by default;
- enforce resource limits at the OS level as well as in its accounting;
- avoid logging secrets or personal data.

## Current status

The 0.1.0 foundation does not execute workloads, allocate device memory or expose a network
service. Its attack surface is limited to host capability probing and JSON output. This will
change as runtime and backend code is added.

## Supported versions

Only the current `main` branch is supported during the foundation phase. There is no long-term
support commitment yet.
