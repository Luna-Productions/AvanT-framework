# Distribution

**Status:** native library archives and Python wheels are produced by the release
workflow. The former CLI npm launcher and shell installer were removed with the
discontinued CLI. TypeScript, Rust and C# bindings are source packages that
consume the native archive; they are not published release artifacts yet.

## 1. Artifacts

| Artifact | Contents | Status |
| --- | --- | --- |
| `avant-<os>-<arch>.tar.gz` / `.zip` | Headers, static libraries, C ABI shared library and CMake package files | Built by the release workflow |
| `avant-<version>-<os>-<arch>.tar.gz` / `.zip` | Version-pinned copy of the archive | Built by the release workflow |
| `avant-<version>-*.whl` | Python package with the pybind11 extension | Built by the release workflow |
| `avant-<version>.tar.gz` (sdist) | Python source distribution | Built by the release workflow |
| `SHA256SUMS` | SHA-256 of every release artifact | Generated at publish time |
| `release-manifest.json` | `avant.release/v1` machine-readable manifest | Generated at publish time |

There is no `avant` executable, CLI launcher or `install.sh` in the 0.5.0
release surface. The TypeScript package is a library binding, not a CLI.

## 2. Platform matrix

| Platform | Native archive | C ABI library | Python wheel | TS / Rust / C# bindings | Verification |
| --- | --- | --- | --- | --- | --- |
| Linux x86_64 (glibc) | Yes | Yes | Yes | Source packages, tested locally | CI build, test, C and Rust fixtures; binding jobs configured |
| Linux ARM64 (glibc) | Planned | Planned | Planned | Compatibility target | Not published |
| macOS x86_64 | Yes | Yes | No | Source packages, not runtime-verified | CI build and test |
| macOS ARM64 | Yes | Yes | No | Source packages, not runtime-verified | CI build and test |
| Windows x86_64 | Yes | Yes | No | Source packages, not runtime-verified | CI build and test |
| Android arm64-v8a | No | Cross-build only | No | Not built | Feasibility cross-build only |

Linux ARM64 remains in the compatibility plan. musl/Alpine, Windows ARM64,
Android and Termux are not supported. See
[android-portability.md](android-portability.md) for the cross-build evidence
and the unverified runtime items.

## 3. Native archive layout

```text
include/avant/...            C++ headers
include/avant/capi/avant.h   C ABI header
lib/libavant_*.a             static libraries
lib/libavant.so*             C ABI shared library
lib/cmake/AvanT/             CMake package configuration
```

Consumers use `find_package(AvanT CONFIG REQUIRED)` and link `AvanT::ahr`,
`AvanT::construction`, `AvanT::capi` or another exported target.

## 4. Python wheel

The wheel is built with scikit-build-core. It contains:

- the `avant` Python package;
- the `_avant` pybind11 extension.

It does not contain C++ headers, static libraries or the C ABI shared library.
Users who need native integration install the native archive or build from
source.

## 5. Language binding packages

The TypeScript, Rust and C# bindings live under `bindings/` and are distributed
as source packages in the repository:

- TypeScript: `(cd bindings/typescript && npm pack)` produces an npm tarball;
- Rust: `cargo package --manifest-path bindings/rust/Cargo.toml` produces a
  `.crate`;
- C#: `dotnet pack bindings/csharp/AvanT/AvanT.csproj -c Release` produces a
  NuGet package.

None of these packages includes the native library, and none is published by the current
release workflow. A consumer installs the native archive or builds the native
library, then points the binding at that library. Publishing packages with
platform-native assets remains open work.

## 6. Trust model

- The release workflow runs tests before packaging.
- Every archive and wheel receives a SHA-256 checksum.
- `SHA256SUMS` and `release-manifest.json` are published with the release.
- Signatures and an SBOM are not yet implemented and are not claimed.

## 7. Reproducing a release

```bash
cmake -S . -B build/release \
  -DCMAKE_BUILD_TYPE=Release \
  -DAVANT_BUILD_TESTS=ON \
  -DAVANT_BUILD_CAPI=ON
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure
cmake --install build/release --prefix stage
tar -C stage -czf avant-linux-x86_64.tar.gz .
```

Python:

```bash
python -m build
```
