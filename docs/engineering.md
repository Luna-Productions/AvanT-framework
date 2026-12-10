# Engineering guide

## 1. Build requirements

- CMake 3.20 or newer.
- A C++20 compiler: GCC 12+, Clang 15+, or MSVC 19.30+.
- Ninja recommended.
- Linux, macOS and Windows have CPU and memory discovery branches in CI. Peak-RSS
  reporting is Linux-only; other platforms report `0` rather than inventing a value.
- The current release line is `0.4.0`. Public API and schema stability rules are in
  [compatibility.md](compatibility.md).

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Runtime test:

```bash
./build/dev/tests/avant_tests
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

JSON output, C ABI status mapping, installed CMake package consumption, installed
C ABI consumption and timeout/cancellation reports. The installed consumers are
built in CI from `tests/consumer/` and `tests/consumer-capi/`.

### Hardware tests

GPU and other accelerator tests must be gated by an explicit environment variable, for example
`AVANT_TEST_CUDA=1`. If the hardware or driver is absent, the test is skipped with a clear
message. A skipped hardware test is not a passed hardware test.

### C ABI and Rust tests

`tests/capi/consumer.c` exercises the C header, ownership, status mapping and
execution. `tests/capi/rust` is a Cargo fixture that links `libavant` and calls
the same surface from Rust. CTest runs the Rust fixture when `cargo` is
available and skips it otherwise. A skipped fixture is not a passed fixture.
The safe Rust crate in `bindings/rust`, the TypeScript package in
`bindings/typescript` and the C# library in `bindings/csharp` have separate
suites; CI is configured to run all three on Linux x86_64.

### Packaging tests

CI installs the project into a temporary prefix and builds both installed
consumers. Release archives are produced from `cmake --install`; checksums are
verified at publish time. A dry run or cross-build is not a substitute for
native tests on a target platform.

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

### Language binding tests

The TypeScript, Rust and C# suites run against the built native library, not a
mock:

```bash
AVANT_CAPI_LIB_DIR="$PWD/build/dev" cargo test --manifest-path bindings/rust/Cargo.toml
npm ci --prefix bindings/typescript
AVANT_CAPI_LIB_DIR="$PWD/build/dev" npm test --prefix bindings/typescript
AVANT_CAPI_LIB_DIR="$PWD/build/dev" \
  dotnet run --project bindings/csharp/AvanT.Tests/AvanT.Tests.csproj -c Release
```

They cover ABI negotiation, capability discovery, AHNR validation, accepted and
rejected builds, capacity reports, execution, malformed documents and disposed
handles. A binding test that only checks library loading is not sufficient.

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
- Rust, Node.js and .NET are only needed for their binding suites. A native build
  does not require them.
- Do not add a dependency only for a test helper if a small local test harness is sufficient.

## 8. Packaging and distribution

- CMake exports `AvanT::core`, `AvanT::hardware`, `AvanT::runtime`,
  `AvanT::compute`, `AvanT::scheduler`, `AvanT::fabric`, `AvanT::device`,
  `AvanT::construction`, `AvanT::evolution`, `AvanT::ahr` and `AvanT::capi`.
- Public headers are installed under `include/avant`, including
  `include/avant/capi/avant.h`.
- `avant_capi` builds a versioned shared library named `avant` with C ABI v1,
  tested on Linux x86_64. Static C++ libraries remain the default for the other
  targets.
- Package config and version files are installed under `lib/cmake/AvanT`.
- `scripts/release-manifest.mjs` produces `avant.release/v1` metadata from the
  actual artifacts.
- Python wheels and sdists are built with scikit-build-core.
- There is no CLI, CLI npm launcher or shell installer in the 0.4.0
  distribution. The TypeScript package is a library binding.
- See [distribution.md](distribution.md) for the support matrix and trust model.

## 9. Security

- Never execute untrusted workloads in the AvanT host process.
- Run agents as unprivileged users.
- Do not store platform credentials in AvanT.
- Verify artifact digests before execution.
- Keep the C ABI free of hidden downloads, shell execution and install-time scripts.
- Enforce resource limits at the OS level as well as in AvanT accounting.
- Treat device nodes as privileged resources.
- A local daemon is not implemented; do not claim one.
- Report vulnerabilities according to [SECURITY.md](../SECURITY.md).

## 10. Review checklist

- Does the change preserve the capacity invariants?
- Does it add a capability claim without a real probe or test?
- Are error paths explicit and resource releases guaranteed?
- Are public headers free of vendor types?
- Are tests deterministic and hardware-independent where possible?
- Is the documentation status still accurate?
- Is the change minimal and within the stated scope?
