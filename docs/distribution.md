# Distribution

**Status:** native library archives and Python wheels are produced by the release
workflow. The former npm launcher and shell installer were removed with the
discontinued CLI.

## 1. Artifacts

| Artifact | Contents | Status |
| --- | --- | --- |
| `avant-<os>-<arch>.tar.gz` / `.zip` | Headers, static libraries, C ABI shared library and CMake package files | Built by the release workflow |
| `avant-<version>-<os>-<arch>.tar.gz` / `.zip` | Version-pinned copy of the archive | Built by the release workflow |
| `avant-<version>-*.whl` | Python package with the pybind11 extension | Built by the release workflow |
| `avant-<version>.tar.gz` (sdist) | Python source distribution | Built by the release workflow |
| `SHA256SUMS` | SHA-256 of every release artifact | Generated at publish time |
| `release-manifest.json` | `avant.release/v1` machine-readable manifest | Generated at publish time |

There is no `avant` executable, npm package or `install.sh` in the 0.4.0
release surface.

## 2. Platform matrix

| Platform | Native archive | C ABI library | Python wheel | Verification |
| --- | --- | --- | --- | --- |
| Linux x86_64 (glibc) | Yes | Yes | Yes | CI build, test, C and Rust fixtures |
| Linux ARM64 (glibc) | Planned | Planned | Planned | Not published |
| macOS x86_64 | Yes | Yes | No | CI build and test |
| macOS ARM64 | Yes | Yes | No | CI build and test |
| Windows x86_64 | Yes | Yes | No | CI build and test |

Linux ARM64 remains in the compatibility plan. musl/Alpine, Windows ARM64,
Android and Termux are not supported.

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

## 5. Trust model

- The release workflow runs tests before packaging.
- Every archive and wheel receives a SHA-256 checksum.
- `SHA256SUMS` and `release-manifest.json` are published with the release.
- Signatures and an SBOM are not yet implemented and are not claimed.

## 6. Reproducing a release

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
