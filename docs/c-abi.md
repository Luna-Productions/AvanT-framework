# AvanT C ABI

**Status:** implemented. ABI version 1. The Rust fixture in
`tests/capi/rust` calls this surface successfully on Linux x86_64. macOS and
Windows build the shared library in CI; runtime verification of the Rust fixture
is currently Linux-only.

## 1. Header and library

```c
#include "avant/capi/avant.h"
```

The `avant_capi` target builds `libavant.so` on Linux, `libavant.dylib` on
macOS and `avant.dll` on Windows. CMake consumers use `AvanT::capi`.

```cmake
find_package(AvanT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE AvanT::capi)
```

## 2. Versioning and structure negotiation

- `AVANT_CAPI_ABI_VERSION` is the compile-time ABI version.
- `avant_capi_abi_version()` returns the runtime ABI version.
- `avant_capi_version_string()` returns the engine version.
- `avant_version_json()` returns `{"schema":"avant.version/v1","version":"..."}`.
- Structures that may grow begin with `struct_size` and `abi_version`.
- `avant_capabilities.physical_gpu_count` counts physical display controllers
  discovered on the host. It does not expose VRAM and does not imply a GPU
  execution backend.
- The caller sets `struct_size = sizeof(struct)` and
  `abi_version = AVANT_CAPI_ABI_VERSION`.
- The library writes only the fields that fit in `struct_size`.
- A mismatched `abi_version` returns `AVANT_STATUS_VERSION_MISMATCH`.

## 3. Ownership

| Object | Release |
| --- | --- |
| `avant_engine*` | `avant_engine_destroy()` |
| `avant_machine*` | `avant_machine_destroy()` |
| `char*` returned through an out parameter | `avant_string_free()` |
| `const char*` such as the version string | Do not free; static storage |

Handles are opaque registry identifiers. The library never dereferences a
caller-provided handle pointer. A destroyed or foreign handle is not found in
the live-handle registry and returns `AVANT_STATUS_INVALID_ARGUMENT`. Handles
are scoped to one loaded library instance; do not pass a handle to another
process or another copy of `libavant`.

The shared-library `SOVERSION` is the C ABI version (`1`), independent of the
project release version. A consumer should verify `avant_capi_abi_version()`
before using any other symbol.

Handle destruction is not synchronized with concurrent calls on the same handle.
Serialize `avant_engine_destroy()` and `avant_machine_destroy()` with any other
operation that uses that handle. Distinct handles may be used concurrently.

## 4. Errors

`avant_status` maps the C++ `StatusCode`:

| C status | Meaning |
| --- | --- |
| `AVANT_STATUS_OK` | The call completed |
| `AVANT_STATUS_INVALID_ARGUMENT` | Invalid document or handle |
| `AVANT_STATUS_UNSUPPORTED` | The machine or feature is not implemented |
| `AVANT_STATUS_RESOURCE_EXHAUSTED` | Backing capacity or allocation failed |
| `AVANT_STATUS_UNAVAILABLE` | A required host capability is unavailable |
| `AVANT_STATUS_INTERNAL` | Unexpected internal failure |
| `AVANT_STATUS_VERSION_MISMATCH` | ABI version negotiation failed |

A caller-provided `avant_error` receives the status and a bounded message when
its `struct_size` and `abi_version` match this library. Otherwise the call still
returns a status but cannot write the error object. C++ exceptions never cross
the boundary.

## 5. Functions

```c
uint32_t avant_capi_abi_version(void);
const char* avant_capi_version_string(void);
avant_status avant_version_json(char** out_json, avant_error* error);
const char* avant_status_name(avant_status status);

avant_status avant_engine_create(avant_engine** out_engine,
                                 avant_error* error);
void avant_engine_destroy(avant_engine* engine);

avant_status avant_engine_capabilities(avant_engine* engine,
                                       avant_capabilities* out_capabilities,
                                       avant_error* error);
avant_status avant_engine_capabilities_json(avant_engine* engine,
                                            char** out_json,
                                            avant_error* error);
avant_status avant_engine_devices_json(avant_engine* engine,
                                       char** out_json,
                                       avant_error* error);

avant_status avant_engine_validate_ahr_json(avant_engine* engine,
                                            const char* document,
                                            size_t length,
                                            char** out_json,
                                            avant_error* error);

avant_status avant_engine_build_ahr_json(avant_engine* engine,
                                         const char* document,
                                         size_t length,
                                         avant_machine** out_machine,
                                         char** out_json,
                                         avant_error* error);

avant_status avant_machine_report_json(avant_machine* machine,
                                       char** out_json,
                                       avant_error* error);
avant_status avant_machine_capacity_json(avant_machine* machine,
                                         char** out_json,
                                         avant_error* error);

avant_status avant_machine_execute(avant_machine* machine,
                                   const char* operation,
                                   const char* dtype,
                                   uint32_t matrix_size,
                                   uint32_t threads,
                                   uint64_t timeout_ms,
                                   char** out_json,
                                   avant_error* error);

avant_status avant_machine_execute_json(avant_machine* machine,
                                        const char* document,
                                        size_t length,
                                        char** out_json,
                                        avant_error* error);

void avant_machine_destroy(avant_machine* machine);
void avant_string_free(char* string);
```

`avant_engine_validate_ahr_json` returns `AVANT_STATUS_OK` when the document
parsed, even when the report says `valid: false`. Inspect the JSON.

`avant_engine_build_ahr_json` returns `AVANT_STATUS_UNSUPPORTED` or
`AVANT_STATUS_INVALID_ARGUMENT` for a rejected machine. It still writes the
`avant.ahr-build/v1` report when `out_json` is non-NULL and leaves
`*out_machine` NULL.

`avant_machine_execute` returns `AVANT_STATUS_OK` when an
`avant.execution/v1` report was produced. Inspect `succeeded` and `state` in the
report.

## 6. Rust example

```rust
use std::ffi::{CStr, CString};
use std::os::raw::c_char;

#[repr(C)]
struct AvantError {
    struct_size: u32,
    abi_version: u32,
    status: i32,
    message: [c_char; 512],
}

#[link(name = "avant")]
extern "C" {
    fn avant_capi_abi_version() -> u32;
    fn avant_engine_create(out: *mut *mut std::ffi::c_void,
                           error: *mut AvantError) -> i32;
}

fn main() {
    assert_eq!(unsafe { avant_capi_abi_version() }, 1);
    // See tests/capi/rust for the complete fixture.
}
```

Build the Rust fixture with the library directory exported:

```bash
AVANT_CAPI_LIB_DIR=build/dev cargo run --manifest-path tests/capi/rust/Cargo.toml
```

The safe crate in `bindings/rust` wraps the same functions with `Engine` and
`Machine` types and `Drop` ownership:

```rust
let engine = avant::Engine::new()?;
let build = engine.build_ahr(document)?;
```

## 7. Language bindings

The C ABI is the native contract used by the TypeScript, Rust and C# wrappers.
Python uses pybind11 over the C++ API and is listed for completeness:

| Binding | Path | Transport | Tested status |
| --- | --- | --- | --- |
| Python | `python/` | pybind11 extension | Linux x86_64 |
| TypeScript | `bindings/typescript/` | Koffi FFI | Linux x86_64 |
| Rust | `bindings/rust/` | `extern "C"` + RAII | Linux x86_64 |
| C# | `bindings/csharp/` | P/Invoke + `SafeHandle` | Linux x86_64 |

The TypeScript, Rust and C# wrappers check `avant_capi_abi_version()` before
creating an engine, free native strings with `avant_string_free`, and preserve
the build report when a machine is rejected. None of them starts a subprocess or
introduces a second engine implementation. See
[bindings/README.md](../bindings/README.md).

## 8. Stability claim

ABI v1 is exercised by a C consumer, a C++ unit test, the Rust fixture, the safe
Rust crate, the TypeScript package and the C# library. The fixture and language
suites are configured to run in CI on Linux x86_64. No ABI stability is claimed
beyond the tested surface. Additive functions may be added; breaking changes
require a new ABI version.
