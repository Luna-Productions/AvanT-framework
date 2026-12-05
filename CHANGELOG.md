# Changelog

All notable changes to AvanT are documented here. The format follows Keep a Changelog and the
project uses semantic versioning.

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
