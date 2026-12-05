# Ecosystem audit — 2026-12-05

This audit covers the AvanT 0.2.0 runtime and the 0.3.0 artificial compute fabric, plus the
ZipCloud integration boundary. It records what was verified, what was changed, and what remains. It is intentionally blunt about the difference
between measured capability and claims.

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
| `ctest --preset dev` | 4/4 pass |
| `avant doctor --json` | Valid JSON, `avant.capabilities/v1` |
| `avant plan` | Feasible CPU plan and fail-closed GPU plan |
| Package install + consumer `find_package` | Pass |
| Warnings | `-Wall -Wextra -Wpedantic -Werror` clean |

## 3. Findings and disposition

| Severity | Finding | Evidence | Disposition |
| --- | --- | --- | --- |
| P0 | The project had no way to execute a workload, so it could not be a compute framework yet. | `avant` exposed only `doctor` and `plan`; docs said execution was not implemented. | **Implemented** `avant run` with a deterministic CPU matrix-multiply workload, threaded execution, measured wall/CPU time, checksum and peak RSS. |
| P0 | A runtime report could be confused with device telemetry. | No runtime module existed. | The report labels process-local CPU utilization and estimated working set explicitly. GPU telemetry is still absent and not claimed. |
| P1 | The planner is advisory and creates no reservation. | `plan()` warnings and `docs/architecture.md`. | Kept advisory; `run` revalidates against a measured snapshot. Reservation leases remain next work. |
| P1 | No cancellation or timeout in the execution path. | New `Runtime::execute` has no cancellation token. | Open. The API shape must be decided before adding threads that cannot be stopped. |
| P1 | No versioned execution artifact format. | `cpu-matmul` is a built-in workload, not a file format. | Open. A versioned artifact is required before arbitrary model or kernel input. |
| P1 | No GPU discovery or execution. | `capabilities.cpp` reports `gpu: false`. | Correctly fail-closed. Do not add a backend until it discovers and executes a test kernel. |
| P1 | No logical AI fabric contract; clients could confuse logical units with physical capacity. | No fabric module existed. | **Implemented** `avant.fabric/v1` with physical provenance, zero-capacity unavailable pools, framework adapter status and explicit limitations. |
| P2 | `avant plan` accepted RAM/VRAM only in whole gigabytes, so a 512 MB request became 1 GB. | `main.cpp` parsed `--ram-gb`/`--vram-gb`. | **Fixed** with additive `--ram-mb`/`--vram-mb`; ZipCloud sends exact megabytes. |
| P1 | No profiler, memory engine, builder or distributed scheduler. | Architecture marks them proposed. | Open by design; a profiler without a runtime would invent metrics. |
| P2 | JSON escaping was duplicated in three modules. | `capabilities.cpp`, `planner.cpp`, `execution.cpp`. | Runtime has a local helper; consolidation into `core/json` is next cleanup. |
| P2 | Pre-1.0 package compatibility used `SameMajorVersion`, which treats all 0.x versions as compatible. | `CMakeLists.txt`. | Changed to `SameMinorVersion` for the 0.2.0 package. |
| P2 | CI runs only Linux/GCC. | `.github/workflows/ci.yml`. | Open. Add a Clang and release-preset matrix. |

## 4. What changed in 0.3.0

- Added `include/avant/fabric/fabric.hpp` and `src/fabric/fabric.cpp`.
- Added `AvanT::fabric` to the build, install and package export set.
- Added `avant fabric [--json]` emitting `avant.fabric/v1`.
- Added CPU AI, accelerator, host-memory and device-memory pools with physical provenance.
- Added fabric tests and a `avant_fabric_json` CTest.
- Added `docs/fabric.md`, contract documentation and terminology.
- Added exact `--ram-mb`/`--vram-mb` plan options.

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
