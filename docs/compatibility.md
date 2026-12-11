# Compatibility and stability policy

**Status:** current release line is `0.4.x`. The project is not yet `1.0.0`; the
rules below describe the intended contract for the maturation work and the
guarantees that already hold.

AvanT has seven compatibility surfaces:

1. the C++20 library API under `include/avant/`;
2. the versioned C ABI in `include/avant/capi/avant.h`;
3. versioned JSON documents exchanged by the library, C ABI and language bindings;
4. the official Python package under `python/src/avant`;
5. the TypeScript package under `bindings/typescript/`;
6. the Rust crate under `bindings/rust/`;
7. the C# library under `bindings/csharp/`.

They are versioned independently. A JSON schema major version does not imply a
library major version, and a library version does not silently change a schema.

## 1. Release versions

AvanT follows semantic versioning for the library and the C ABI:

- `MAJOR` changes when a public C++ API or a versioned JSON contract breaks.
- `MINOR` adds backward-compatible API, operations, reports or C ABI functions.
- `PATCH` fixes behavior without changing a public signature or schema.

The `0.x` line is a maturation line. Backward compatibility is a goal, not a
guarantee, until `1.0.0`. Any break before `1.0.0` must be called out in
`CHANGELOG.md` with the old and new behavior.

## 2. Public C++ API

The public API is the installed header tree:

```text
include/avant/core/
include/avant/hardware/
include/avant/memory/
include/avant/runtime/
include/avant/scheduler/
include/avant/fabric/
include/avant/device/
include/avant/construction/
include/avant/compute/
include/avant/evolution/
include/avant/ahr/
include/avant/capi/
include/avant/version.hpp
```

Anything under `src/`, `tests/`, `scripts/` or a private `namespace
detail` is not a public API.

Rules:

- Public functions return `Status` or `Result<T>` for expected failures.
- Public functions are `[[nodiscard]]` when ignoring a result is a bug.
- Public headers do not include vendor SDK headers.
- A removed or renamed public symbol requires a major version bump after
  `1.0.0`, and a changelog entry before `1.0.0`.
- Additive fields and additive overloads are preferred over replacement.
- The C++ ABI is not stable. The default build produces static libraries.
  Rebuild consumers when changing compiler, standard library or AvanT version.
- The C ABI is implemented at version 1. It uses explicit ABI version and
  structure-size negotiation. It is not declared stable beyond the tested
  functions and platforms.

## 3. JSON contract rules

Every contract carries a `schema` field such as `avant.workload/v1`.

- The major suffix is the contract version.
- Additive fields are allowed within the same major version.
- Readers ignore unknown members unless a member is required for safe
  execution.
- Readers fail closed on a missing or invalid required member.
- Duplicate JSON keys are rejected.
- A new required field, a renamed field, a changed field meaning or a removed
  field requires a new major schema.
- Unknown enum-like values are rejected rather than guessed.
- `avant.version/v1` is the machine-readable version response.
- Reports state limitations and provenance explicitly; a consumer must not
  infer physical capacity from a logical or simulated field.

The compatibility matrix in [api-contracts.md](api-contracts.md#9-compatibility-matrix)
lists each contract and its status.

## 4. Lifetime and thread-safety rules

| Type | Lifetime / thread-safety |
| --- | --- |
| `Status`, `Result<T>` | Value types. `Result::value()` on an error aborts; check `ok()` first. |
| `HostMemoryEngine` | Copyable handle over shared accounting state; `allocate()` and `stats()` are internally synchronized. |
| `HostAllocation` | Move-only RAII ownership. Destruction returns bytes to the originating engine. |
| `compute::Tensor` | Copies share the same `HostAllocation`. Operations return new tensors. Do not mutate a tensor while another thread reads it. |
| `compute::execute_operation` | Reentrant for independent tensors and allocators. The supplied allocator must be safe for the call. |
| `compute::execute_graph` | One graph execution is synchronous and may run independent nodes concurrently. Independent executions may run concurrently if their allocators, selectors and stop tokens are independent. Callbacks must be thread-safe when `threads > 1`. |
| `Runtime` | `execute()` is `const`; `active_` is atomic. `shutdown()` prevents new executions but does not interrupt an in-flight call. |
| `ReservationBook` | Process-wide and internally synchronized. Leases are move-only RAII. |
| `DeviceRegistry` | Mutations are synchronized. `find()` returns a pointer valid only until the next mutation. Use `snapshot()` before executing concurrently. |
| `CompiledDevice` | Value type. A snapshot is independent of later registry changes. |
| `EvolutionReport` | Value type produced from local measurements; no live state. |

The engine is a single process. It does not provide multi-tenant isolation,
untrusted-workload sandboxing or machine-wide reservations.

## 5. Resource limits

| Limit | Value | Behavior |
| --- | --- | --- |
| Legacy CPU matrix size | `2..2048` | `invalid_argument` outside the range |
| Benchmark graph matrix size | `2..2048` | `invalid_argument` outside the range |
| Tensor dimensions | positive, overflow checked | `invalid_argument` or `resource_exhausted` |
| Allocation alignment | power of two, up to 4096 | `invalid_argument` otherwise |
| Retained output values | 64 per tensor | `values_truncated = true` |
| Timeout | `0..INT64_MAX` milliseconds | `invalid_argument` above the range |
| Graph nodes | dependency-ready, bounded by `threads` | queue depth is a configuration limit, not concurrency |

Memory is never invented. A tensor allocation must go through a
`BufferAllocator` backed by a `HostMemoryEngine` with a measured or explicitly
declared limit. Host RAM is never reported as device VRAM.

## 6. Error and exit-code model

Library failures use `StatusCode`:

| Code | Meaning |
| --- | --- |
| `invalid_argument` | Malformed input or unsupported parameter value |
| `unsupported` | Known feature with no implementation in this build |
| `not_found` | Unknown device, operation, queue or file |
| `resource_exhausted` | Capacity, allocation or thread limit exceeded |
| `unavailable` | Required measured capability is unavailable |
| `internal` | Invariant failure |

C ABI status mapping:

| C status | C++ status |
| --- | --- |
| `AVANT_STATUS_OK` | Success |
| `AVANT_STATUS_INVALID_ARGUMENT` | `invalid_argument` |
| `AVANT_STATUS_UNSUPPORTED` | `unsupported` |
| `AVANT_STATUS_NOT_FOUND` | `not_found` |
| `AVANT_STATUS_RESOURCE_EXHAUSTED` | `resource_exhausted` |
| `AVANT_STATUS_UNAVAILABLE` | `unavailable` |
| `AVANT_STATUS_INTERNAL` | `internal` |
| `AVANT_STATUS_VERSION_MISMATCH` | ABI negotiation failure |

A machine build that is rejected returns a non-OK status while still producing
the `avant.ahr-build/v1` report when `out_json` is non-NULL. A validation call
returns `AVANT_STATUS_OK` for a parsed document even when the report says
`valid: false`.

## 7. Platform support

| Platform | Discovery | CPU execution | Language bindings | CI |
| --- | --- | --- | --- | --- |
| Linux x86_64 | Implemented, cgroup-aware | Implemented | Python, TypeScript, Rust and C# verified locally | Yes for C++/Python; binding jobs configured |
| macOS arm64 | Implemented | Implemented | Not runtime-verified | Yes |
| Windows x86_64 | Implemented | Implemented | Not runtime-verified | Yes |
| Linux arm64 | Build expected, no release artifact | Implemented | Compatibility target | No |
| Android arm64-v8a | Cross-build only, not executed | Not verified | Not built | No |
| GPU / accelerator | Not implemented | Not implemented | Not applicable | No |
| Distributed / remote | Not implemented | Not implemented | Not applicable | No |

A platform is not "verified" because it compiles. It is verified when the CI job
runs discovery, construction and execution tests on that platform.

## 8. Language bindings

The TypeScript, Rust and C# bindings are wrappers over the C ABI; Python is a
pybind11 extension over the C++ API. None is a separate engine implementation.
The native library remains the source of truth for capability discovery, AHNR
validation, capacity accounting and execution provenance.

### Python

The Python package is a compiled extension, not a separate implementation. Its
public surface is the set of classes and functions exported by `import avant`
and documented in [python.md](python.md).

- The extension reports the same `kVersion` as the native library.
- Python exceptions are a typed view of `StatusCode`; a native failure is never
  converted into a silent fallback.
- `MemoryEngine`, `Tensor` and `HostAllocation` lifetime rules are the native
  rules. A tensor keeps its allocation alive after the engine object is
  released.
- Heavy native calls release the GIL, but Python objects are not made
  thread-safe by that release. Do not mutate a workload or device while another
  thread executes it.
- Wheels are CPython-version and platform specific. The Python object ABI is not
  stable across CPython releases.
- Python API changes follow the same `CHANGELOG.md` rule as C++ API changes.
  Before `1.0.0`, a breaking Python change is allowed with a changelog entry.

### TypeScript

- The package uses Koffi FFI and loads `libavant` in-process. It does not spawn a
  subprocess.
- Handles are released with `dispose()`. A disposed engine or machine raises a
  typed `AvantError`.
- `buildAhr` returns a report for a rejected machine and throws only when no
  native report exists.
- The package is tested locally on Linux x86_64 with Node.js 24; the CI job
  targets Node.js 22. macOS and Windows are not runtime-verified yet.
- The TypeScript API follows the same `CHANGELOG.md` rule as the C ABI.

### Rust

- The crate links `libavant` through the system linker and owns handles with
  `Drop`.
- `Engine` and `Machine` do not add thread-safety guarantees beyond the C ABI.
- `build_ahr` returns `AhrBuildResult`; a rejected machine is represented by
  `machine: None` plus the report, not by an error.
- The crate is tested on Linux x86_64. ABI compatibility is checked at runtime
  before `Engine::new` creates a handle.
- The Rust API follows the same `CHANGELOG.md` rule as the C ABI.

### C#

- The library uses P/Invoke and owns handles through `SafeHandle`.
- `ConfigureLibraryPath` must run before the first P/Invoke call when the
  native library is not on the loader path.
- `BuildAhr` returns `AhrBuildResult`; a rejected machine is represented by
  `Accepted == false` plus the report, not by an exception.
- The library targets .NET 8 and is tested on Linux x86_64. macOS and Windows are
  not runtime-verified yet.
- The C# API follows the same `CHANGELOG.md` rule as the C ABI.

## 9. Deprecation

Before `1.0.0`, a deprecated API or contract field is documented in
`CHANGELOG.md` and kept for at least one minor release when practical. After
`1.0.0`, deprecation requires:

1. a documented replacement;
2. a compiler deprecation attribute for C++ symbols where possible;
3. at least one minor release of overlap;
4. removal only in a major release.

## 10. What is not promised

- C++ ABI stability.
- Bit-exact results across compilers, architectures or optimization levels.
- Portable performance or linear scaling.
- GPU, device-memory, distributed or remote execution.
- Safe in-process execution of untrusted code.
- A stable Python ABI across CPython versions or platforms; wheels are built
  per interpreter and platform.
- A stable C ABI beyond the tested version-1 surface, or a local daemon, before
  those guarantees are explicitly published.
