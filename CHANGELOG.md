# Changelog

All notable changes to AvanT are documented here. The format follows Keep a Changelog and the
project uses semantic versioning.

## [Unreleased]

### Added

- `avant plan --workload` and `--framework` for workload-aware planning. Unsupported values are
  infeasible with explicit reasons.
- `selected_backend` in feasible `avant.plan/v1` decisions and workload/framework fields in the
  request object. These are additive fields within the existing contract.
- CLI tests for unsupported workloads and framework JSON.

### Changed

- Planner tests cover supported and unsupported workload/framework combinations.

## [0.3.0] - 2026-12-05

### Added

- `AvanT::fabric` library and `avant fabric` command.
- Implemented `avant.fabric/v1` contract with measured CPU AI pools, host/device memory domains,
  framework adapter status and explicit limitations.
- Fabric tests proving logical CPU capacity does not exceed measured logical cores, host memory
  is not device memory, and accelerator/device-memory pools report zero capacity without a backend.
- `avant plan --ram-mb` and `--vram-mb` for exact megabyte requests.
- `install.sh` for release or source installation without a git checkout, with checksum
  verification and dry-run support.
- Tag-driven release workflow publishing Linux x86_64, macOS x86_64 and macOS arm64 archives
  with SHA-256 checksums.
- `docs/fabric.md`, `docs/install.md`.

### Changed

- Version bumped to 0.3.0.
- CLI now provides `help`, `version`, `completion`, `--format`, typed command help and
  `avant.error/v1` JSON errors. Fabric and capability output use aligned tables.
- Terminal text output uses colored headings, dimmed labels and status colors on TTYs, with
  `--no-color`, `NO_COLOR` and `CLICOLOR=0` opt-outs. JSON output is never colorized.
- Package exports `AvanT::fabric`.

### Notes

- The fabric is read-only and advisory. It creates no reservation lease.
- No GPU, device-memory, distributed or framework backend is implemented.

## [0.2.0] - 2026-12-05

### Added

- `AvanT::runtime` CPU execution library with a deterministic, threaded `cpu-matmul` workload.
- `avant run` command with `--matrix-size`, `--threads`, `--ram-mb` and `--json`.
- Implemented `avant.execution/v1` report with checksum, wall/CPU time, normalized thread
  utilization and peak RSS.
- Runtime tests for success, determinism, thread over-request, RAM under-request, unsupported
  workload and shutdown.
- `docs/runtime.md` and `docs/ecosystem-audit-2026-12-05.md`.

### Changed

- Version bumped to 0.2.0.
- Capability report now says CPU execution is available and GPU execution is not.
- Package compatibility changed from `SameMajorVersion` to `SameMinorVersion` for pre-1.0
  releases.
- C++ module scanning is disabled; the project does not use C++ modules.

### Notes

- CPU execution is still built-in and has no cancellation, timeout or reservation lease.
- GPU, device memory, profiler, builder, daemon and ZipCloud integration remain future work.

## [0.1.0] - 2026-12-05

### Added

- C++20/CMake foundation with presets, install rules and package exports.
- Core `Status`, `Result<T>` and UTC time utilities.
- Linux host CPU and host memory discovery.
- Versioned `avant.capabilities/v1` JSON capability report.
- Advisory CPU/RAM feasibility planner and `avant plan` command.
- Fail-closed GPU/VRAM request handling with explicit reasons.
- CTest unit and CLI tests.
- Architecture, terminology, technology evaluation, integration, API contract, roadmap and
  engineering documentation.
- Architecture decision records for C++20/CMake, the ZipCloud process boundary and capacity
  semantics.
- Linux GitHub Actions CI workflow.

### Notes

- No workload execution, GPU backend, memory engine, profiler, builder, C ABI, daemon or
  ZipCloud integration exists in this release.
- Host RAM is not reported as VRAM.
- GPU requests are rejected until a real GPU backend is implemented.
