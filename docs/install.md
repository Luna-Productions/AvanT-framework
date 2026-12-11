# Install and consume AvanT

AvanT is a C++20 engine with these supported consumption paths:

1. CMake C++ package (`AvanT::core`, `AvanT::construction`, `AvanT::ahr`, ...).
2. Versioned C ABI shared library (`AvanT::capi`, `libavant.so`).
3. Python package (`import avant`).
4. TypeScript package (`@luna-productions/avant`, source-distributed).
5. Rust crate (`avant`, source-distributed).
6. C# library (`LunaProductions.AvanT`, source-distributed).

The discontinued `avant` command-line binary and its npm/shell installer are not
part of the 0.5.0 distribution.

## 1. Build from source

Requirements:

- CMake 3.20 or newer;
- a C++20 compiler;
- Ninja (recommended);
- Python 3.9+ and pybind11 for the Python extension.

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

Release build:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
```

## 2. Install the native libraries

```bash
cmake --install build/release --prefix /usr/local
```

The install tree contains:

```text
include/avant/...            public C++ headers
include/avant/capi/avant.h   C ABI header
lib/libavant_core.a          static C++ libraries
lib/libavant_ahr.a
lib/libavant.so              versioned C ABI shared library
lib/cmake/AvanT/             CMake package configuration
```

Set `-DAVANT_BUILD_CAPI=OFF` to skip the shared library, or
`-DAVANT_INSTALL_NATIVE=OFF` to skip native installation.

## 3. Consume the C++ package

```cmake
cmake_minimum_required(VERSION 3.20)
project(MyApp LANGUAGES CXX)
find_package(AvanT CONFIG REQUIRED)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE AvanT::ahr)
```

```cpp
#include "avant/ahr/machine.hpp"

auto spec = avant::ahr::parse_machine_spec(document);
auto build = avant::ahr::build_machine(spec.value());
```

Available targets include `AvanT::core`, `AvanT::hardware`, `AvanT::runtime`,
`AvanT::compute`, `AvanT::scheduler`, `AvanT::fabric`, `AvanT::device`,
`AvanT::construction`, `AvanT::evolution`, `AvanT::ahr` and `AvanT::capi`.

## 4. Consume the C ABI

```cmake
project(MyRustBridge LANGUAGES C)
find_package(AvanT CONFIG REQUIRED)
add_executable(my_bridge main.c)
target_link_libraries(my_bridge PRIVATE AvanT::capi)
```

The shared library is named `libavant.so` on Linux, `libavant.dylib` on macOS
and `avant.dll` on Windows. See [c-abi.md](c-abi.md).

## 5. Install the Python package

```bash
python -m pip install .
```

or build a wheel:

```bash
python -m pip install build
python -m build
python -m pip install dist/*.whl
```

The wheel contains the pybind11 extension and the `avant` Python package. It
does not install the C++ headers or the C ABI shared library.

## 6. TypeScript, Rust and C# bindings

The language bindings are thin wrappers over the C ABI. They require the native
shared library and do not bundle a second engine.

TypeScript:

```bash
npm ci --prefix bindings/typescript
AVANT_CAPI_LIB_DIR=/usr/local/lib npm test --prefix bindings/typescript
```

Rust:

```bash
AVANT_CAPI_LIB_DIR=/usr/local/lib \
  cargo test --manifest-path bindings/rust/Cargo.toml
```

C#:

```bash
AVANT_CAPI_LIB_DIR=/usr/local/lib \
  dotnet run --project bindings/csharp/AvanT.Tests/AvanT.Tests.csproj -c Release
```

See [bindings/README.md](../bindings/README.md) for library discovery,
ownership and the full API examples.

## 7. Verify an installation

C++ consumer:

```bash
cmake -S tests/consumer -B build/consumer \
  -DCMAKE_PREFIX_PATH=/usr/local
cmake --build build/consumer
./build/consumer/avant_consumer
```

C ABI consumer:

```bash
cmake -S tests/consumer-capi -B build/consumer-capi \
  -DCMAKE_PREFIX_PATH=/usr/local
cmake --build build/consumer-capi
./build/consumer-capi/avant_capi_consumer
```

Python:

```bash
python -c "import avant; print(avant.__version__)"
```

TypeScript, Rust and C#:

```bash
AVANT_CAPI_LIB_DIR=/usr/local/lib cargo test --manifest-path bindings/rust/Cargo.toml
AVANT_CAPI_LIB_DIR=/usr/local/lib npm test --prefix bindings/typescript
AVANT_CAPI_LIB_DIR=/usr/local/lib \
  dotnet run --project bindings/csharp/AvanT.Tests/AvanT.Tests.csproj -c Release
```

## 8. Platform support

| Platform | Native library | C ABI | Python | TypeScript / Rust / C# |
| --- | --- | --- | --- | --- |
| Linux x86_64 (glibc) | Verified locally and in CI | Verified locally and in CI | Verified in CI | Verified locally; CI job configured |
| Linux ARM64 (glibc) | Compatibility target | Compatibility target | Compatibility target | Compatibility target |
| macOS x86_64 / ARM64 | CI build and test | CI build | Not yet built | Not yet runtime-verified |
| Windows x86_64 | CI build and test | CI build | Not yet built | Not yet runtime-verified |
| Android arm64-v8a | Cross-build only | Cross-build only | Not built | Not built |

Unsupported platforms are not claimed. musl/Alpine, Windows ARM64 and
Android/Termux are not currently supported. The Android cross-build is recorded
in [android-portability.md](android-portability.md); it is not a runtime
support claim.
