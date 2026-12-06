# Engineering guide

## 1. Build requirements

- CMake 3.20 or newer.
- A C++20 compiler: GCC 12+, Clang 15+, or MSVC 19.30+.
- Ninja recommended.
- Linux, macOS and Windows have CPU and memory discovery branches in CI. Peak-RSS
  reporting is Linux-only; other platforms report `0` rather than inventing a value.
- The current release line is `0.3.0`. Public API and schema stability rules are in
  [compatibility.md](compatibility.md).

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Runtime test:

```bash
./build/dev/avant run --matrix-size 64 --threads 2 --json
```

Release:

```bash
cmake --preset release
cmake --build --preset release
```

Install:

```bash
cmake --install build/release --prefix /usr/local
```

## 2. Project conventions

- Namespaces: lowercase, `avant`.
- Types: `PascalCase` (`CpuInfo`, `PlanDecision`).
- Functions and variables: `snake_case`.
- Private data members: trailing underscore (`logical_cores_`).
- Headers: `.hpp`; sources: `.cpp`.
- Public headers live under `include/avant/`; implementations under `src/`.
- Format with `.clang-format`; do not reformat unrelated code in a feature change.
- Keep public headers free of vendor SDK includes.
- Prefer `std::string_view` for read-only inputs and `std::string` for owned values.
- Avoid exceptions in the public API; return `Status` or `Result<T>`.
- Use `[[nodiscard]]` on fallible or value-returning functions.
- No `using namespace` in headers.
- No global mutable state.

## 3. Error handling

- `Status` carries a `StatusCode` and a human-readable message.
- `Result<T>` carries a value or a non-ok `Status`.
- Do not ignore a `Status` or `Result`.
- A public API must not throw across a C ABI boundary.
- An internal exception, if unavoidable, is caught at the boundary and converted to a status.
- Error messages state what failed and, where possible, the measured values that caused it.
- Do not log secrets, tokens or personal data.

## 4. Testing strategy

### Unit tests

Pure logic: status formatting, cgroup parsing, planner decisions, request validation, memory
accounting, reservation release and JSON structure. These run on every platform with no special
hardware.

### Integration tests

CLI invocation, JSON output, process exit codes, installed CMake package consumption and
timeout/cancellation reports. The installed-package consumer is built in CI from
`tests/consumer/`.

### Hardware tests

GPU and other accelerator tests must be gated by an explicit environment variable, for example
`AVANT_TEST_CUDA=1`. If the hardware or driver is absent, the test is skipped with a clear
message. A skipped hardware test is not a passed hardware test.

### Distribution tests

`tests/install/test_distribution.sh` exercises the installer lifecycle against a local release
archive and packs/installs the real npm platform package. It checks checksum failure, manifest
verification, clean uninstall, native exit-code propagation and unsupported-platform errors.
Run it after a debug build:

```bash
./tests/install/test_distribution.sh
```

The fake archive validates control flow; it is not a substitute for native tests on a target
platform. Do not describe a platform as verified from a dry run.

### Python binding tests

The official bindings are built and tested from a wheel, not from the source
directory, so packaging defects are visible:

```bash
python -m build --wheel
python -m venv /tmp/avant-test
/tmp/avant-test/bin/pip install dist/*.whl pytest
/tmp/avant-test/bin/python -m pytest python/tests -q
```

The suite checks discovery, architecture round-trips, compilation, workload
execution, tensor allocation and accounting, exception mapping, concurrent
execution and GIL release. `python -m build` also builds the source distribution;
install that in a second clean environment when packaging metadata changes.

### Contract tests

Contract fixtures live under `tests/fixtures/`. Tests cover valid and invalid
`avant.request/v1` documents, unknown additive fields and schema-version rejection. Do not let a
schema change silently break a versioned external consumer.

### Performance tests

Keep benchmarks separate from correctness tests. Record hardware, driver, compiler, build type,
artifact version, warm-up, sample count and variance. Do not compare results from different
hardware without labeling them.

The repository harness is [benchmarks/run.sh](../benchmarks/run.sh). It records the host,
git commit, compiler, requested and clamped thread count, raw per-sample JSON and a
median summary. Run it after a release build:

```bash
./benchmarks/run.sh
```

A single run is not a performance guarantee. The current kernels are scalar CPU reference
implementations, not optimized BLAS replacements.

## 5. Sanitizers and static analysis

Recommended local commands:

```bash
cmake -S . -B build/asan -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build/asan
ctest --test-dir build/asan --output-on-failure
```

Run `clang-tidy` with the repository configuration when available. Warnings are enabled with
`-Wall -Wextra -Wpedantic`; `-Werror` is available through `AVANT_WARNINGS_AS_ERRORS=ON`.

## 6. Capability claims

Documentation and code must use the following labels consistently:

- **Verified and implemented:** a real code path exists and tests pass.
- **Partially implemented:** some real code exists, with a documented gap.
- **Proposed:** design only; no code path.
- **Research required:** open technical questions; no promise.
- **Not feasible under current assumptions:** explicitly out of scope.

Do not describe a proposed backend as available. Do not put a GPU in a capability report until
a real probe passes. Do not report host RAM as VRAM.

## 7. Dependencies

- Prefer the standard library.
- Every dependency must be license-compatible with Apache-2.0.
- Pin versions and record the source.
- Do not vendor large libraries without a review.
- Keep optional backends optional; a CPU-only build must not require a GPU SDK.
- Do not add a dependency only for a test helper if a small local test harness is sufficient.

## 8. Packaging and distribution

- CMake exports `AvanT::core`, `AvanT::hardware`, `AvanT::runtime`, `AvanT::compute`,
  `AvanT::scheduler`, `AvanT::fabric`, `AvanT::device`, `AvanT::construction` and
  `AvanT::evolution`, plus the `AvanT::cli` executable target.
- Public headers are installed under `include/avant`.
- Release checksum verification fails closed; `--allow-unverified` is an explicit override.
- The `avant` executable is installed under `bin`.
- Package config and version files are installed under `lib/cmake/AvanT`.
- The shell installer writes `share/avant/install-manifest` and supports `--verify` and
  `--uninstall`.
- npm is a launcher only. `packaging/npm/` resolves a platform package and spawns the native
  executable; it must not reimplement CLI behavior or download code at install time.
- `scripts/package-npm.mjs` refuses a version that differs from `CMakeLists.txt` or
  `include/avant/version.hpp`.
- `scripts/release-manifest.mjs` produces `avant.release/v1` metadata from the actual artifacts.
- Static libraries are the default; shared-library support is a future packaging task.
- See [distribution.md](distribution.md) for the support matrix and trust model.

## 9. Security

- Never execute untrusted workloads in the AvanT host process.
- Run agents as unprivileged users.
- Do not store platform credentials in AvanT.
- Verify artifact digests before execution.
- Keep the npm launcher free of runtime downloads, shell execution and postinstall scripts.
- Enforce resource limits at the OS level as well as in AvanT accounting.
- Treat device nodes as privileged resources.
- Keep the local daemon UDS-only by default.
- Report vulnerabilities according to [SECURITY.md](../SECURITY.md).

## 10. Review checklist

- Does the change preserve the capacity invariants?
- Does it add a capability claim without a real probe or test?
- Are error paths explicit and resource releases guaranteed?
- Are public headers free of vendor types?
- Are tests deterministic and hardware-independent where possible?
- Is the documentation status still accurate?
- Is the change minimal and within the stated scope?
