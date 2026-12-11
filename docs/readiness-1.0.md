# 1.0 readiness assessment

**Assessment date:** 2026-12-11
**Current release:** `0.5.0`
**Verdict:** not ready for `1.0.0`. The CPU reference fabric is coherent and
tested, but the stable-interface, hardening and evidence gates below are still
open. This document is the release gate, not a marketing claim.

## 1. Scope of a defensible 1.0

A `1.0.0` release should mean:

- the artificial-hardware mission and its scope boundaries are explicit;
- the measured CPU discovery and execution path is stable;
- the versioned JSON contracts have a frozen `v1` meaning;
- the public C++ API has a documented lifetime and thread-safety contract;
- installation, packaging and CI are reproducible on supported platforms;
- unsupported capacity is rejected rather than emulated;
- performance claims are reproducible and scoped to the host that produced them.

`1.0.0` does **not** require a physical GPU backend. A CPU-only reference fabric
can be a complete `1.0` product if the absence of accelerators is explicit.
CUDA, HIP, Vulkan, SYCL, distributed execution and remote memory are additive
post-`1.0` backends, not reasons to hide the CPU path behind a placeholder.

## 2. Gate status

| Gate | Status | Evidence | Remaining work |
| --- | --- | --- | --- |
| C++20 build and install | Pass | `CMakeLists.txt`, dev/release/sanitizer builds, installed consumer | Keep CI green |
| CPU discovery and cgroup limits | Pass | `avant.capabilities/v1`, cgroup tests, Linux/macOS/Windows CI | ARM64 CI and release artifacts |
| Host-memory accounting | Pass | `HostMemoryEngine` tests, allocation failure paths | Fragmentation/pool metrics |
| CPU matrix runtime | Pass | `avant.execution/v1`, timeout/cancellation tests | Artifact loader |
| Tensor compute engine | Pass for CPU | 20 operations, four dtypes, graph tests, all-dtype benchmark execution | Fuzzing and model-level graphs |
| Construction compiler | Pass for CPU-backed devices | `avant.architecture/v1`, `avant.compiled/v1`, rejection tests | Physical accelerator composition |
| Software GPU | Pass as labelled emulation | `software_emulation: true`, CI tests | Never present as physical acceleration |
| Evolution engine | Experimental | `avant.evolution/v1`, measured candidates, approval flag | Cost model and cross-run history |
| AHNR machine engine | Pass for CPU-backed machines | `avant.ahr/v1`, `avant.ahr-validation/v1`, `avant.ahr-build/v1`, overcommit tests | Physical accelerator backends |
| C ABI for Angius | Pass on Linux x86_64 | C consumer, Rust fixture, safe Rust crate, TypeScript and C# suites | macOS/Windows runtime fixtures |
| JSON contracts | Pass for current `v1` | Contract tests, round-trip tests, schema rejection | Freeze policy and fuzz corpus |
| Public C++ API stability | Incomplete | [compatibility.md](compatibility.md) drafted | Freeze signatures, add deprecation window, audit every header |
| Thread safety and lifetime | Partially audited | Registry snapshot, RAII ownership, atomic runtime state | Race tests and stress tests |
| Resource limits | Pass | Matrix, alignment, timeout and allocation limits | Fuzz malformed documents at scale |
| Distribution | Partial | Native archives, Python wheel, release manifest, language source packages, configured binding CI jobs | Signatures, SBOM, ARM64 artifacts, installed C ABI test on macOS/Windows, published language packages |
| Performance evidence | Partial | `benchmarks/run.sh`, raw per-sample JSON, median summary and report fields; published Linux x86_64 baseline with 3 runs and 15 samples per case | macOS/Windows/ARM64 baselines and variance across named hosts |
| Security posture | Incomplete | Fail-closed parsing, no secrets in reports | Threat model, untrusted-input limits, fuzzing |
| Documentation truthfulness | Pass for 0.5.0 | Status tables, limitations, readiness gate, Android cross-build distinction, performance baseline | Re-audit every release |

## 3. Blocking work for 1.0.0

1. **Freeze the public API.** Audit every installed header, mark the stable
   surface, remove accidental exposure and document lifetime rules. The
   `DeviceRegistry::find()` pointer lifetime is already documented; the remaining
   containers and callbacks need the same treatment.
2. **Harden input handling.** Add a fuzz corpus for JSON, architecture, profile,
   workload and request documents. Set explicit limits for document size, node
   count, tensor rank and value count. A parser must fail closed without
   allocating unbounded memory.
3. **Prove thread safety.** Add stress tests for concurrent independent graph
   executions, registry mutation plus snapshot, and reservation release under
   cancellation. Document which types are not safe to share. The unit suite now
   covers concurrent graph execution and dependency-ready node scheduling, and a
   TSan CI job runs the full unit executable under `setarch -R`.
4. **Freeze `v1` contract meaning.** Add golden fixtures for every report and a
   compatibility test that rejects a removed required field while accepting an
   unknown additive field.
5. **Establish performance evidence.** A Linux x86_64 baseline now exists with
   raw samples and a defined reference suite. Run the same suite on each
   supported platform, study variance across hosts, and publish baselines with
   compiler, build type, CPU, memory, thread count, warm-up and sample count.
   Do not publish a single-run number as a guarantee and do not propose a
   target ratio from one host.
6. **Complete distribution trust.** Produce Linux/macOS/Windows archives,
   checksums, SBOM and signatures. Verify install, update, downgrade and removal
   on each supported platform.
7. **State the security boundary.** AvanT currently executes trusted local
   workloads in-process. `1.0` must say that plainly and must not imply sandboxing
   or multi-tenant isolation.

## 4. Release progression

| Release | Purpose | Exit criteria |
| --- | --- | --- |
| `0.3.x` | Artificial compute fabric | CI green; compute, construction and evolution tests pass |
| `0.4.0` | AHNR engine, C ABI and language bindings | AHNR contract, capacity accounting, C ABI, C/Rust fixtures, TypeScript/Rust/C# wrappers, CLI removed |
| `0.5.0` | Hardening and measurement (released 2026-12-11) | Effective CPU quota, C ABI handle registry, host feature discovery, Android cross-build evidence, reproducible CPU reference baseline. Fuzz corpus and cross-platform binding runtime fixtures remain open 0.9 gates. |
| `0.9.0` | Release candidate | Benchmarks reproducible; packaging signed; docs audited; no open blocker |
| `1.0.0` | Stable CPU reference artificial hardware | All blocking gates above pass; release notes state scope and non-goals |

Version numbers are earned by gates, not by elapsed time. A gate that is not
met keeps the project below `1.0.0`.

## 5. What changed in the 0.5.0 hardening increment

- Added host CPU-feature and read-only physical GPU discovery.
- Made effective CPU capacity consistent and reject an exhausted cgroup quota
  instead of falling back to logical cores.
- Added a deterministic `validate_machine_spec(spec, CpuInfo)` overload.
- Added measured peak RSS, thread utilization, memory domain and explicit
  advisory reservation state to execution reports.
- Reworked C ABI handles into a live registry; stale handles are rejected
  without dereferencing caller memory. `SOVERSION` is the C ABI version (`1`).
- Added Android arm64-v8a cross-build evidence and an unexecuted C ABI probe.
  Android is not a supported platform.
- Added warm-up support and a published Linux x86_64 CPU reference baseline
  with raw samples and named host/build identity.
- Remaining 0.9 gates: fuzz corpus, cross-platform binding runtime fixtures,
  macOS/Windows/ARM64 performance baselines and signed distribution artifacts.

## 6. What changed in the 0.4.0 AHNR increment

- Removed the discontinued `avant` CLI, `tools/`, `packaging/`, CLI npm
  packages, shell installer, completions and CLI-only CI/distribution steps.
- Added `avant::ahr` with `avant.ahr/v1`, `avant.ahr-validation/v1`,
  `avant.ahr-build/v1` and `avant.ahr-capacity/v1`.
- Added separate physical, artificial, backed and unavailable capacity
  accounting with explicit overcommit policy.
- Added a versioned C ABI (`libavant.so`) with opaque handles, structure
  negotiation, status mapping and ownership rules.
- Added C and Rust consumers, plus installed-package C ABI verification.
- Added Python bindings for AHNR machines.
- Added TypeScript, Rust and C# bindings over the C ABI, with binding test suites
  and configured Linux x86_64 CI jobs.
- Added software-GPU VRAM provenance and physical-GPU rejection tests.
- Kept C++20, pybind11 and the existing compute, construction, fabric, device,
  runtime and evolution modules.

## 7. What changed in the 0.3.0 maturation increment

- Added the `avant::compute` tensor and operation graph layer with 20 operations.
- Added `avant.workload/v1` and `avant.workload-execution/v1`.
- Added heterogeneous tensor, vector, reduction and transform processing units.
- Added host-backed `tensor_memory`, `shared_memory` and `unified_memory`.
- Added `hardware operations`, `hardware components` and workload execution.
- Fixed backend selection for non-`uint64` matrix workloads.
- Removed the invented 1 GiB tensor fallback; backend memory now derives from
  measured effective host availability.
- Added safe `DeviceRegistry::snapshot()` for execution.
- Added `node_count` to execution and evolution evidence.
- Added all-operation/all-dtype execution tests and bounded benchmark generation.
- Hardened worker-thread failure cleanup and cancellation reporting.
- Added `benchmarks/run.sh`, raw sample capture and median summaries.
- Added this readiness assessment and the compatibility policy.
- Recorded the artificial-hardware focus and placed external-platform integration on hold.

## 8. Verification commands

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure

cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
```

Run the reproducible benchmark harness after a release build:

```bash
./benchmarks/run.sh
```

## 9. Non-goals for 1.0

- Creating physical CPUs, GPUs, RAM or VRAM.
- Reporting host RAM as device memory.
- Claiming accelerator performance from software emulation.
- Distributed execution without transport and failure tests.
- Transparent execution of untrusted code.
- Bit-exact parity with vendor math libraries.
- Cloud-provider, IaaS, virtual-machine rental, hosting or control-plane responsibilities.
- A mandatory external platform or external control plane.
