# AvanT Rust binding

Safe Rust bindings over the AvanT C ABI. The crate does not reimplement the
engine; it owns `avant_engine` and `avant_machine` handles, maps
`avant_status` to a Rust error type and releases native strings with
`avant_string_free`.

## Build the native library first

```bash
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAVANT_BUILD_TESTS=ON
cmake --build build/dev
```

The build script looks for `build/dev` by default. To use another installation:

```bash
AVANT_CAPI_LIB_DIR=/path/to/lib cargo test
```

On Linux and macOS the build script adds an rpath for the selected directory. On
Windows, put `avant.dll` next to the test executable or on `PATH`.

## Use

From a checkout, add a path dependency:

```toml
[dependencies]
avant = { path = "bindings/rust" }
```

```rust
use avant::Engine;

let engine = Engine::new()?;
let capabilities = engine.capabilities()?;
let validation = engine.validate_ahr(document)?;
let build = engine.build_ahr(document)?;

if let Some(machine) = build.machine {
    let report = machine.execute("matmul", "uint64", 8, 1, 0)?;
    println!("{report}");
}
# Ok::<(), avant::Error>(())
```

`build_ahr` returns `AhrBuildResult`. A rejected machine is not an error when the
C ABI produced a build report: `machine` is `None` and `report_json` contains
the `avant.ahr-build/v1` document. Malformed documents and invalid requests
return `Err`.

## Test

```bash
AVANT_CAPI_LIB_DIR="$PWD/build/dev" cargo test --manifest-path bindings/rust/Cargo.toml
```

## Limits

The binding is ABI version 1 and is tested on Linux x86_64. The crate is
source-distributed in this repository (`publish = false`) and is not on
crates.io. It does not add thread-safety guarantees beyond the C ABI. Do not
send an `Engine` or `Machine` across threads unless the native contract is
extended and tested for that use.
