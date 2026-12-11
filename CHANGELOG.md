# Changelog

All notable changes to AvanT are documented here. The format follows Keep a Changelog and the
project uses semantic versioning.

## [0.5.0] - 2026-12-11

### Added

- Host CPU-feature discovery and read-only physical GPU discovery through
  `avant.hardware-gpu/v1`; GPU execution remains unavailable.
- Deterministic `validate_machine_spec(spec, CpuInfo)` overload for callers that
  already measured the host.
- Measured `peak_rss_bytes`, `thread_utilization_percent` and `memory_domain` in
  execution reports, plus explicit advisory reservation state for the tensor
  graph path.
- Android arm64-v8a cross-build preset and an unexecuted C ABI probe. Android is
  not a supported platform; see `docs/android-portability.md`.
- Benchmark warm-up control, host/build identity capture, raw per-sample JSON
  and a published Linux x86_64 reference baseline in `benchmarks/reference/`.
- C ABI tests for destroyed engine and machine handles.

### Changed

- Effective CPU capacity is computed consistently. An exhausted cgroup quota is
  rejected with `host.cpu_unknown` instead of falling back to logical cores.
- C ABI handles are registry tokens rather than caller-dereferenced pointers.
  Destroyed or foreign handles return `AVANT_STATUS_INVALID_ARGUMENT`.
- The shared-library `SOVERSION` is the C ABI version (`1`), independent of the
  project release version. The C ABI contract remains version 1.
- Graph execution no longer treats a machine memory capacity limit as the
  workload reservation demand.
- Documentation now separates Android cross-build evidence from runtime support
  and records the performance methodology and limitations.

### Known gaps

- Fuzzing, cross-platform binding runtime fixtures, macOS/Windows/ARM64
  performance baselines and signed distribution artifacts remain open gates for
  `0.9.0` and `1.0.0`; see `docs/readiness-1.0.md`.

## [0.4.0] - 2026-12-10

### Added

- `avant::ahr`, the AHNR machine engine: `avant.ahr/v1` machine
  specifications, `avant.ahr-validation/v1`, `avant.ahr-build/v1` and
  `avant.ahr-capacity/v1` reports.
- Separate physical, artificial, backed, unavailable and execution capacity
  accounting, with an explicit overcommit policy.
- Versioned C ABI in `include/avant/capi/avant.h` and the `avant_capi` shared
  library (`AvanT::capi`) with opaque handles, structure negotiation, status
  mapping and documented ownership.
- C consumer `tests/capi/consumer.c`, Rust fixture `tests/capi/rust` and an
  installed-package C ABI consumer.
- Python bindings for AHNR machine parsing, validation, build and execution.
- TypeScript package `@luna-productions/avant` in `bindings/typescript/`,
  using Koffi FFI over the C ABI with typed errors, RAII-style disposal and a
  six-test Node.js suite.
- Safe Rust crate `avant` in `bindings/rust/`, with opaque engine/machine
  handles, `Drop` ownership, typed status mapping and a five-test suite.
- C# library `LunaProductions.AvanT` in `bindings/csharp/`, with P/Invoke,
  `SafeHandle` ownership, an explicit native-library resolver and a runnable
  test program.
- CI jobs for the Rust, TypeScript and C# bindings on Linux x86_64.
- `AVANT_BUILD_BENCHMARKS` and `avant_bench`, an AHNR-based benchmark harness.
- `compile_architecture(spec, cpu)` overload for compiling against an existing
  measured host snapshot. The AHNR engine uses it so validation and compilation
  share one measurement.

### Removed

- The discontinued `avant` command-line product: `tools/`, the CLI target,
  argument parsing, command dispatch, logo target, completions and CLI tests.
- npm/npx packages and launchers under `packaging/`, `scripts/package-npm.mjs`
  and the npm publication workflow.
- The shell installer, CLI-only distribution tests and CLI command
  documentation.
- CLI-only CI packaging and publication steps.

### Fixed

- macOS release builds with the Apple libc++ shipped by Xcode 16.4: JSON
  numbers use a classic-locale stream instead of floating-point
  `std::from_chars`, and `avant/core/stop.hpp` provides a portable stop-token
  surface when `std::stop_token` or `std::jthread` is unavailable.

### Changed

- README and documentation now describe AvanT as the AHNR artificial hardware
  engine of the Luna Productions ecosystem, with Angius as a separate consumer,
  and document the Python, TypeScript, Rust and C# consumption paths.
- Benchmark harness now drives `avant_bench` instead of the removed CLI.
- Release workflow publishes native archives, checksums and the release
  manifest without npm artifacts.

### Added in the 0.3.0 line (included here)


- Official Python API: `import avant` loads a compiled pybind11 extension over
  the native framework. The package exposes fabric and capability discovery,
  architecture parsing/serialization/compilation, explicit `MemoryEngine` tensor
  allocation, the operation catalog, workload execution, execution reports and
  the evolution engine. Native calls release the GIL, and status codes map to
  typed Python exceptions.
- `pyproject.toml` / scikit-build-core packaging for the `avant` wheel, a
  `py.typed` marker, a 20-test pytest suite and a Linux CPython CI job that
  builds the wheel and sdist and tests both in clean environments.
- `avant::to_json(const ArchitectureSpec&)` serializes `avant.architecture/v1`
  documents; the output round-trips through `parse_architecture`.
- Dependency-ready workload scheduling: independent nodes run concurrently
  inside the requested `threads` budget, while dependency chains stay ordered.
  Reports add `scheduler`, `max_active_nodes` and per-node `worker_threads`, and
  node records remain in deterministic topological order.
- Faster kernels: typed raw-storage dispatch with an `i-k-j` row-accumulator
  `matmul` for `f32`, `f64`, `i64` and `u64`, the same row-accumulator shape in
  the legacy `cpu-matmul` runtime, and a row-parallel `attention` kernel with
  per-worker score and output rows. Results remain deterministic and the
  benchmark harness records the improvement.
- A ThreadSanitizer CI job runs the full unit executable with ASLR disabled so
  concurrent graph execution is checked for data races.
- Workload-node `unit` and `memory_space` affinity, honored by the construction
  runtime; cross-space inputs are copied through a declared host interconnect,
  measured and verified. Execution reports add per-node `memory_space`,
  `input_transfer_bytes`, `input_transfer_ns`, `input_transfer_us` and a graph-level `transfers`
  array. Units not connected to the requested space fail instead of being
  silently rerouted.
- Canonical repository links now point to
  `https://github.com/Luna-Productions/AvanT-framework` in CMake metadata,
  badges, citation metadata, installer defaults, package metadata and docs.
- `avant::compute` tensor and operation graph engine: typed host-backed tensors,
  a versioned operation catalog, CPU kernels, topological workload execution,
  cooperative cancellation/timeout, per-node measurement and deterministic
  checksums.
- `avant.workload/v1` workload documents and `avant.workload-execution/v1`
  execution reports.
- CPU kernels for `matmul`, element-wise arithmetic, activations, scaling,
  reductions, transpose, reshape, softmax, layer normalization and attention.
- Heterogeneous CPU processing units: `tensor`, `vector`, `reduction`,
  `transform`, `specialized` and `general` kinds are executable through
  `cpu-kernel`.
- Host-backed `tensor_memory`, `shared_memory` and `unified_memory` spaces for
  constructed devices and workload execution.
- `cpu-tensor` workload registry entry and `cpu-kernel` execution backend.
- `avant hardware operations` and `avant hardware components` catalog commands.
- Interconnect endpoint validation that rejects non-host-backed transfer
  mechanisms instead of modeling them as instantaneous.
- `avant hardware execute --workload FILE|-` and `--memory-space ID`; without an
  explicit space, the runtime selects the first host-backed space whose connected
  units support every graph node.
- `avant hardware transfer --spec FILE|- --from ID --to ID --bytes N` and the
  `avant.transfer/v1` contract for measured, verified host-memory transfers over
  compiled interconnects.
- Bounded evolution search controls: `--max-candidates`, `--thread-options`,
  `--unit-options`, `--queue-depths`, `--no-parallel`, `--no-software-gpu`,
  `--no-wide` and `--no-hierarchical`, with per-candidate `mutation` labels and a
  separate `selection` object.
- Compute and workload unit tests, heterogeneous and attention CLI fixtures, and
  `docs/compute-engine.md`.
- `node_count` evidence in `avant.execution/v1` and `avant.evolution/v1` reports.
- `DeviceRegistry::snapshot()` for an owned device copy safe to use during
  concurrent execution, plus `kMaxCpuMatrixSize` as the public legacy runtime
  bound.
- Reproducible benchmark harness under `benchmarks/`, with host/build identity,
  raw per-sample JSON and a median summary.
- `docs/compatibility.md` and `docs/readiness-1.0.md` define the stability policy
  and the remaining release gates.
- ADR 0006 records the artificial-hardware mission, the external-platform scope boundary and
  the decision to place ZipCloud development on hold.
- npm/npx distribution through `avant-framework` and platform packages for Linux x86_64, Linux
  ARM64, macOS x86_64/ARM64 and Windows x86_64. The JavaScript launcher only resolves and spawns
  the native `avant` executable; it performs no install-time download.
- Installer lifecycle: `--verify` and `--uninstall`, a `share/avant/install-manifest` with
  per-file SHA-256 hashes, staged source builds, stale-file cleanup on update and explicit
  platform overrides for testing.
- Prerelease tags publish npm packages with the `next` dist-tag and a GitHub prerelease; stable
  tags use `latest`.
- `avant.release/v1` release manifest, combined `SHA256SUMS`, npm tarballs and Windows x86_64
  zip artifacts in tagged releases.
- Distribution integration tests covering installer lifecycle, checksum failures, npm pack,
  clean-project install, native execution and exit-code preservation.
- `docs/distribution.md` with the audit, alternatives, support matrix, lifecycle and trust model.

- Strict shared JSON parser: canonical number grammar, duplicate-key rejection and Unicode
  surrogate-pair handling.
- `avant.request/v1` accepts optional `vram_mb` and `vram_gb` with conflict and overflow checks.
- `avant version --json` and `--version --json` emit `avant.version/v1`.
- `avant plan --request=FILE` and `--request -` for stdin request documents.
- Declarative `avant.hardware/v1` artificial-hardware definitions and
  `avant fabric create --spec FILE|-`, with bounded logical CPU/host-memory slices
  and explicitly simulated accelerator/device-memory pools.
- `avant.device/v1` artificial device report with lifecycle, provenance, resource mappings,
  operations, memory domains, backend status and limits. `cpu:0` is executable; `gpu:0` is
  present and unavailable with zero capacity.
- AI operation registry: all documented tensor operations are implemented on the CPU;
  unknown operations are rejected by the planner and builder.
- `avant.profile/v1` hardware profiles for general compute, inference, training and fine-tuning.
- `avant.build/v1` builder validation for CPU-valid profiles, with explicit rejection of GPU,
  VRAM, accelerator-required, proposed-operation, unsupported-dtype and over-capacity requests.
- `avant hardware`, `avant hardware profiles` and `avant hardware build` CLI commands, including
  declarative `--profile-file FILE|-` documents.
- Artificial hardware construction engine with `avant.architecture/v1` and `avant.compiled/v1`.
  Processing-unit composition, host-memory construction, interconnect validation, backend
  mapping, FIFO queues, device registration and execution validation are implemented.
- `avant hardware construct` / `compile` and `avant hardware execute` CLI commands.
- CPU-backed artificial GPU composition with explicit `software_emulation: true`; physical GPU,
  CUDA, HIP, Vulkan and SYCL backends remain unavailable.
- `ExecutionBackend` interface for future physical backends, with only `cpu-matmul` available.
- `ConstructedMemory` with host-space allocation limits, RAII ownership and measured host
  transfers; non-host domains remain unavailable.
- Additive `device_kind`, `execution_class`, `queue_id`, `processing_unit`, `memory_space` and
  `software_emulation` fields in `avant.execution/v1`.
- Behavioral construction tests for valid composition, rejection, real execution, memory
  limits, registration, timeout cleanup and installed consumers.
- `docs/construction-engine.md`.
- Experimental Architectural Evolution Engine: `avant evolve` analyzes measured local capacity,
  generates a rule-based candidate space, constructs and executes each candidate, and
  recommends the fastest measured result. It never applies a recommendation without explicit
  user approval.
- `avant.evolution/v1` report with candidate composition, real wall-time/checksum evidence,
  rejection reasons, bottleneck categories, recommendations and explicit limitations.
- Evolution candidates: serial reference, parallel CPU, software tensor GPU, wide software GPU
  and an optional hierarchical host-memory probe for memory-intensive workloads.
- Unit and CLI tests for evolution success, unsupported operation and usage errors, plus CI JSON
  validation.
- `docs/artificial-computing-architecture.md` and `docs/evolution-engine.md`.
- `avant plan --operation ID` and additive `request.operation` in `avant.plan/v1`.
- `avant.execution/v1` reports `device_id`, `backend` and `provenance`.
- `docs/artificial-hardware.md`.
- Monochrome ASCII AvanT mark with standard and compact renderings, shown at the
  interactive CLI entry point, after a successful install, and via `avant --logo`.
- Brand reference artwork in `docs/brand/`.
- Effective hardware discovery: host capacity is separate from affinity, cgroup v1/v2 CPU
  quotas and cgroup memory limits. Fractional quotas are represented as `double`.
- Native macOS and Windows discovery branches. They are implemented but have not been verified
  on this Linux development host.
- `HostMemoryEngine` with aligned host allocation, overflow-safe limits, current/peak accounting
  and RAII ownership. The CPU runtime now allocates through this engine.
- Execution lifecycle states, cooperative cancellation with `std::stop_token`, and a real
  `avant run --timeout-ms` timeout that stops workers before joining them.
- Process-local `ReservationBook` with RAII leases and release tests for success, timeout and
  cancellation paths.
- Workload/framework registry used by the planner, fabric and runtime.
- Versioned `avant.request/v1` documents and `avant plan --request FILE`.
- Shared `avant::json` parser/serializer used by request parsing and all JSON writers.
- Additive effective-capacity, lifecycle, reservation and memory fields in
  `avant.capabilities/v1`, `avant.fabric/v1`, `avant.plan/v1` and `avant.execution/v1`.
- Fabric pools for pinned, device, unified and peer memory, all unavailable with zero capacity.
- cgroup parser fixtures, JSON/request tests, memory-engine tests, reservation tests and CLI
  tests for request documents and timeouts.
- CI matrix for Linux GCC, Linux Clang, ASan/UBSan, macOS and Windows, plus an installed-package
  consumer test.
- `docs/hardware-discovery.md` and `docs/memory-engine.md`.

### Changed

- The construction runtime now reports whether independent nodes overlapped
  instead of always claiming sequential execution. Queue depth remains a
  configuration limit, not a concurrency guarantee.
- Repositioned AvanT as an artificial computational architecture construction framework.
  External-platform integration is on hold and out of AvanT 1.0 scope; resource, execution,
  memory, device and distributed primitives remain because they support artificial hardware.
- The `doctor` report now advertises the `cpu-kernel` tensor backend and the
  scalar-kernel limitation.
- The builder selects `cpu-kernel` for non-`uint64` matrix workloads instead of
  sending every `matmul` request to the integer-only `cpu-matmul` backend.
- Constructed tensor execution derives its memory limit from measured effective
  host availability instead of an invented 1 GiB fallback.
- Evolution reports now use `recommended_candidate`, `recommendation_reason`,
  `recommendation_speedup`, `requires_user_approval` and `applied` instead of
  `selected_candidate`, `selection_reason` and `selected_speedup`.
- Operation discovery, planning and construction now share the compute operation
  catalog. Operation dtypes accept both short (`f64`) and descriptive (`float64`)
  names.
- README and construction, CLI, compute and evolution documentation now describe
  the tensor engine, heterogeneous composition and recommendation-only evolution.
- Release builds now run the test suite before packaging, and npm publication is gated by a
  protected `npm` environment and `NPM_TOKEN`. Package generation rejects version mismatches.
- CLI and installer output are monochrome; `--no-color` and `NO_COLOR` remain accepted for compatibility.
- CLI rejects stray positional arguments, unknown help targets, unsupported `--json` modes,
  duplicate/conflicting plan options and zero-sized RAM requests with exit code `64`.
- Planner decisions use effective CPU and memory capacity rather than host capacity alone.
- `avant.plan/v1` includes a `capacity` object; `avant.execution/v1` includes `state`,
  `termination_reason`, `reservation` and `memory` objects.
- The installer now fails closed when a release checksum is missing or cannot be checked.
  `--allow-unverified` is an explicit insecure override.
- `avant run` exits `3` when execution is cancelled or times out.
- Fabric reports process-local reservations and cooperative cancellation as implemented.

### Fixed

- Worker-thread creation failure now joins already-started operation workers
  before returning `resource_exhausted`, instead of leaving joinable threads to
  terminate the process.
- A pre-cancelled operation and a cancellation during chunked work now return
  `unavailable` instead of a successful partial result.
- Attention rejects a negative explicit scale instead of silently substituting
  the default.
- Device execution snapshots the registry entry before use, so a concurrent
  registry mutation cannot invalidate the device pointer.
- `node_count` is populated for the legacy matrix runtime, tensor graph reports
  and evolution candidates instead of remaining zero.

### Notes

- Reservations are process-local. They are not machine-wide, distributed or a node-daemon lease.
- GPU execution, device memory, pinned memory, peer memory, profiler, daemon, distributed
  execution and optional Python bindings remain proposed or research work. `tensor_memory`,
  `shared_memory` and `unified_memory` are host-backed arenas, not physical device memory.
- The construction engine composes software execution structures. A software GPU executes on
  the host CPU and is not physical GPU acceleration. Physical GPU construction, asynchronous
  interconnects and distributed devices remain unimplemented.
- macOS and Windows results must be reported from their CI runners; local Linux success is not
  evidence for those platforms.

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
