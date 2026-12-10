> **Historical note:** this audit describes the 0.3.0 tree before the 0.4.0 CLI removal.
> Commands such as `avant doctor` and `avant run` no longer exist; the underlying engines do.

# Ecosystem audit — 2026-12-05

> **Historical record.** This audit covered the AvanT 0.2.0 runtime, the 0.3.0 artificial compute
> fabric and the now-paused ZipCloud integration. It is retained for traceability and is not
> current roadmap guidance. ZipCloud development is on hold; active work follows
> [ADR 0006](decisions/0006-artificial-hardware-focus.md).

This audit records what was verified, what was changed, and what remained. It is intentionally
blunt about the difference between measured capability and claims.

## 1. Method

- Read the public headers, implementations, CLI, tests, CMake, CI and docs.
- Built AvanT with the `dev` preset and ran CTest.
- Executed the CLI against the current host, including JSON validation.
- Installed the package and built a consumer with `find_package(AvanT)`.
- Cross-checked the ZipCloud control-plane contracts against the AvanT schemas.
- Installed the missing .NET 8 and Rust toolchains in the sandbox to run the other project's
  tests. Those toolchains are not part of AvanT's runtime dependencies.

## 2. Verified baseline

| Check | Result |
| --- | --- |
| `cmake --preset dev` / build | Pass |
| `ctest --preset dev` | 72/72 pass (current increment) |
| `avant doctor --json` | Valid JSON, `avant.capabilities/v1` |
| `avant plan` | Feasible CPU plan and fail-closed GPU plan |
| Package install + consumer `find_package` | Pass |
| Warnings | `-Wall -Wextra -Wpedantic -Werror` clean |

## 3. Findings and disposition

| Severity | Finding | Evidence | Disposition |
| --- | --- | --- | --- |
| P0 | The project had no way to execute a workload, so it could not be a compute framework yet. | `avant` exposed only `doctor` and `plan`; docs said execution was not implemented. | **Implemented** `avant run` with a deterministic CPU matrix-multiply workload, threaded execution, measured wall/CPU time, checksum and peak RSS. |
| P0 | A runtime report could be confused with device telemetry. | No runtime module existed. | The report labels process-local CPU utilization and estimated working set explicitly. GPU telemetry is still absent and not claimed. |
| P1 | The planner is advisory and creates no reservation. | `plan()` warnings and `docs/architecture.md`. | Planner remains advisory; `run` acquires a process-local RAII reservation. |
| P1 | No cancellation or timeout in the execution path. | New `Runtime::execute` has no cancellation token. | **Fixed:** cooperative `std::stop_token`, timer timeout, joined workers. |
| P1 | No versioned execution artifact format. | `cpu-matmul` was a built-in workload, not a file format. | **Implemented** `avant.workload/v1` graphs and `avant.workload-execution/v1` reports. Model weight loading and checkpoint artifacts remain open. |
| P1 | No GPU discovery or execution. | `capabilities.cpp` reports `gpu: false`. | Correctly fail-closed. Do not add a backend until it discovers and executes a test kernel. |
| P1 | No logical AI fabric contract; clients could confuse logical units with physical capacity. | No fabric module existed. | **Implemented** `avant.fabric/v1` with physical provenance, zero-capacity unavailable pools, framework adapter status and explicit limitations. |
| P2 | `avant plan` accepted RAM/VRAM only in whole gigabytes, so a 512 MB request became 1 GB. | `main.cpp` parsed `--ram-gb`/`--vram-gb`. | **Fixed** with additive `--ram-mb`/`--vram-mb`; ZipCloud sends exact megabytes. |
| P1 | No profiler, memory engine, builder or distributed scheduler. | Architecture marks them proposed. | Host memory engine, CPU-valid profile builder and CPU-backed construction engine implemented; profiler, physical GPU builder and distributed scheduler remain open. |
| P2 | Architecture design was manual: the construction engine validated one supplied composition but did not compare alternatives. | `avant hardware construct` only validated the document it was given. | **Implemented (experimental):** `avant evolve` generates a rule-based candidate space, constructs and executes each candidate, compares measured wall time, reports bottlenecks and selects a result. Model-graph search and physical accelerators remain open. |
| P2 | JSON escaping was duplicated in three modules. | `capabilities.cpp`, `planner.cpp`, `execution.cpp`. | **Fixed:** shared `avant::json` parser/serializer. |
| P2 | Pre-1.0 package compatibility used `SameMajorVersion`, which treats all 0.x versions as compatible. | `CMakeLists.txt`. | Changed to `SameMinorVersion` for the 0.2.0 package. |
| P2 | CI runs only Linux/GCC. | `.github/workflows/ci.yml`. | **Expanded:** GCC, Clang, ASan/UBSan, macOS, Windows and installed-package consumer. |

## 4. What changed in 0.3.0

- Added `include/avant/fabric/fabric.hpp` and `src/fabric/fabric.cpp`.
- Added `AvanT::fabric` to the build, install and package export set.
- Added `avant fabric [--json]` emitting `avant.fabric/v1`.
- Added CPU AI, accelerator, host-memory and device-memory pools with physical provenance.
- Added fabric tests and a `avant_fabric_json` CTest.
- Added `docs/fabric.md`, contract documentation and terminology.
- Added exact `--ram-mb`/`--vram-mb` plan options.
- Added the experimental Architectural Evolution Engine (`avant evolve`,
  `avant.evolution/v1`) over the construction engine, with measured candidate comparison,
  bottleneck reporting and recommendation.
- Added `docs/artificial-computing-architecture.md` and `docs/evolution-engine.md`.

## 5. What changed in 0.2.0

- Added `include/avant/runtime/execution.hpp` and `src/runtime/execution.cpp`.
- Added `AvanT::runtime` to the install/export set.
- Added `avant run` with `--workload`, `--matrix-size`, `--threads`, `--ram-mb` and `--json`.
- Added `avant.execution/v1` as an implemented contract.
- Added runtime tests for success, determinism, thread over-request, RAM under-request,
  unsupported workload and shutdown.
- Updated the capability report to say CPU execution exists and GPU execution does not.
- Added `docs/runtime.md` and this audit.

## 6. Verification

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
./build/dev/avant fabric --json | python3 -m json.tool
./build/dev/avant run --matrix-size 64 --threads 2 --json | python3 -m json.tool
./build/dev/avant run --matrix-size 512 --threads 1 --ram-mb 1
./build/dev/avant evolve --workload inference --matrix-size 32 --json | python3 -m json.tool
```

The last command exits `2` with `resource_exhausted`, because 1 MiB is below the estimated
working set for a 512 x 512 matrix.

## 7. Next acceptance gates

1. **Execution lifecycle:** cancellation, timeout, explicit reservation and release, with
   tests that prove resources are released after failure.
2. **Artifact contract:** a versioned workload descriptor instead of a hard-coded workload
   name, with a schema and a compatibility test.
3. **Measured telemetry:** per-process CPU/RSS now exists; add optional cgroup/container
   accounting and never present process metrics as host or GPU telemetry.
4. **GPU backend:** discovery and a correctness-checked kernel before any capacity claim.
5. **ZipCloud handshake:** consume `avant.capabilities/v1` and `avant.execution/v1` through a
   process boundary with contract fixtures and error mapping.
6. **Toolchain matrix:** GCC and Clang, debug and release presets, installed-package consumer.

## 8. Integration implications for ZipCloud

ZipCloud now includes an opt-in process adapter (`AvanTRunner` plus `JobExecutor`) that invokes
`avant run --json`, maps success/failure to job states, and persists the versioned
`avant.execution/v1` report in `jobs.result_json`. It is enabled with
`ZIPCLOUD_JOB_EXECUTION=true` and `AVANT_BIN=/path/to/avant`. The end-to-end CPU path was
verified against a running control plane and a real AvanT binary.

Remaining integration work:

1. Add a capability/plan handshake before execution.
2. Add a durable queue and concurrency policy instead of polling SQLite.
3. Add GPU execution only after a real backend and a correctness test exist.
4. Add a telemetry agent so utilization is `measured`, not inferred.
5. Keep the process boundary; do not move execution into the C# control plane.

This is deliberately a process boundary, not an in-process C#/C++ ABI.

## 8. Follow-up implementation audit (same date, later increment)

| Previous finding | Resolution | Evidence |
| --- | --- | --- |
| Linux discovery reported host capacity only | **Fixed** | cgroup v1/v2, affinity, cpuset, fractional quota and effective memory fields; fixtures in `tests/test_main.cpp` |
| No cancellation or timeout | **Fixed** | `std::stop_token` worker checks, timer-driven timeout, cancellation/timeout reports; CLI timeout test |
| No reservations | **Implemented, process-local** | `ReservationBook` and RAII lease; not machine-wide |
| No memory engine | **Implemented for host RAM** | `HostMemoryEngine`, aligned allocation, current/peak accounting, runtime integration |
| JSON escaping duplicated | **Fixed** | `avant::json` parser/serializer in `core/json.cpp` |
| Scattered workload/framework strings | **Fixed** | `scheduler/registry.cpp` used by planner, fabric and runtime |
| No declarative request | **Implemented** | `avant.request/v1`, `avant plan --request`, fixture and round-trip tests |
| Installer skipped missing checksums | **Fixed** | fail-closed verification; `--allow-unverified` is explicit |
| CI was Linux/GCC only | **Expanded** | Linux GCC/Clang, ASan/UBSan, macOS and Windows jobs plus installed-package consumer |
| GPU support | **Still proposed** | No real GPU backend, hardware or test. Not claimed. |
| Profiler, daemon, distributed execution | **Still proposed/research** | No implementation. Not claimed. |
| Builder | **Implemented for CPU-valid profiles** | `avant.profile/v1`, `avant.build/v1`, `avant hardware build`; GPU composition proposed. |

Verification in this increment:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

Local results: 19/19 CTest tests passed on Linux/GCC. The unit executable covers discovery
fixtures, JSON, request validation, memory accounting, reservations, cancellation, timeout,
planner decisions and contracts. macOS and Windows jobs were added but were not executed in this
Linux environment; they must not be reported as passed until the CI runners complete.
