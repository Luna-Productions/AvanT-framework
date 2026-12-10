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

AvanT is a compute framework, not an identity, tenancy, billing or hosting system. The platform
that embeds AvanT is responsible for authentication, authorization, tenant boundaries, network
policy, storage access, secrets and audit.

AvanT must:

- run as an unprivileged process when executing workloads;
- verify release checksums before installing native archives;
- keep distributed bindings free of shell execution, runtime downloads and postinstall scripts;
- receive only the device and file access granted by the platform;
- never receive platform credentials;
- never execute untrusted workloads in its control process;
- verify artifact digests before execution;
- keep any local daemon UDS-only by default;
- enforce resource limits at the OS level as well as in its accounting;
- avoid logging secrets or personal data.

## Current status

The current release executes CPU workloads and exposes no network service. Distribution adds
checksum-verified native archives and Python wheels. The TypeScript, Rust and C# bindings are
source packages and do not bundle the native library. There is no CLI, npm launcher or shell
installer. Checksums provide integrity, not independent authenticity; see
[docs/distribution.md](docs/distribution.md) for the trust model and limitations.

## Supported versions

Only the current `main` branch is supported during the foundation phase. There is no long-term
support commitment yet.
