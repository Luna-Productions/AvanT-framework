# AvanT language bindings

AvanT keeps the C ABI in `include/avant/capi/avant.h` as the single native
contract. The TypeScript, Rust and C# directories are thin wrappers over that
contract; Python is a pybind11 extension over the C++ API. None of them
reimplements the AHNR engine.

| Language | Path | Transport | Status |
| --- | --- | --- | --- |
| Python | `../python/` | pybind11 C++ extension | Implemented, tested on Linux x86_64 |
| TypeScript | `typescript/` | Koffi FFI, no subprocess | Implemented, tested on Linux x86_64 |
| Rust | `rust/` | `extern "C"` + RAII handles | Implemented, tested on Linux x86_64 |
| C# | `csharp/` | P/Invoke + `SafeHandle` | Implemented, tested on Linux x86_64 |
| C | `../tests/capi/consumer.c` | Direct C ABI | Implemented, tested in CI |

## Shared behavior

The TypeScript, Rust and C# bindings:

- verify the runtime ABI version before creating an engine;
- own native handles through RAII, `SafeHandle` or explicit `dispose()`;
- free native strings with `avant_string_free`;
- map `avant_status` to a typed language error;
- return `avant.ahr-build/v1` even when a machine is rejected, and only raise
  an error when the native call produced no report;
- leave unsupported hardware and software-emulation provenance explicit.

## Native library

Build the native library first:

```bash
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAVANT_BUILD_TESTS=ON
cmake --build build/dev
```

Each binding documents its library discovery rules. The common controls are
`AVANT_CAPI_LIB_DIR` (directory) and, for TypeScript, `AVANT_LIBRARY_PATH`
(file). The C# binding also accepts an explicit path through
`AvantNative.ConfigureLibraryPath`.

## Verification

```bash
AVANT_CAPI_LIB_DIR="$PWD/build/dev" cargo test --manifest-path bindings/rust/Cargo.toml
npm ci --prefix bindings/typescript
AVANT_CAPI_LIB_DIR="$PWD/build/dev" npm test --prefix bindings/typescript
AVANT_CAPI_LIB_DIR="$PWD/build/dev" \
  dotnet run --project bindings/csharp/AvanT.Tests/AvanT.Tests.csproj -c Release
```

The CI workflow is configured to run these jobs on Linux x86_64. macOS and
Windows are not yet runtime-verified for the language bindings.
