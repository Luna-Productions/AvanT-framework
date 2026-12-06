# Install AvanT

AvanT can be installed without cloning the repository. The installer downloads a
prebuilt release archive when one is available. If no archive exists for the host,
it downloads the source tarball and builds a Release install with CMake. After a successful
interactive install it prints the monochrome AvanT ASCII mark. The installer never emits ANSI
color, including in errors and warnings.

## npm and npx

Developers who already use Node.js can run the native CLI through npm. The npm
package is only a launcher; it contains no reimplementation of AvanT and performs
no download at install time.

```bash
npx avant-framework doctor
npx avant-framework@0.3.0 version

npm install -g avant-framework
avant hardware profiles
npm update -g avant-framework
npm uninstall -g avant-framework
```

The current npm release installs the matching platform package for Linux x86_64,
macOS x86_64, macOS ARM64 or Windows x86_64. A Linux ARM64 package name is defined
but not published yet. Unsupported platforms fail with a clear message and a
pointer to the source installer. See
[distribution.md](distribution.md) for the package family, support matrix and
security model.

## Python

The official Python package is a compiled pybind11 extension. It is not installed
by `install.sh` and does not install the native CLI. Build a wheel from the
source tree or use a wheel attached to a release:

```bash
python -m pip install build
python -m build --wheel
python -m pip install dist/*.whl
python -c "import avant; print(avant.__version__)"
```

The wheel currently targets Linux x86_64 CPython 3.12 and 3.13. Source builds
use the same CMake project and require a C++20 compiler, CMake 3.20 or newer and
`pybind11` through the isolated build environment. See
[python.md](python.md) for the API and platform limits.

## Quick install without Node

```bash
curl -fsSL https://raw.githubusercontent.com/Luna-Productions/AvanT-framework/main/install.sh | sh
```

The default prefix is `$HOME/.local`. Add `$HOME/.local/bin` to `PATH`:

```bash
export PATH="$HOME/.local/bin:$PATH"
avant version
avant doctor
```

## Pin a version

```bash
curl -fsSL https://raw.githubusercontent.com/Luna-Productions/AvanT-framework/main/install.sh \
  | sh -s -- --version 0.3.0
```

The installer looks for `avant-0.3.0-<os>-<arch>.tar.gz` on the matching GitHub
release. Published installer targets are Linux x86_64, macOS x86_64 and macOS
arm64. Linux ARM64 detection exists, but no Linux ARM64 release archive is
published yet. Windows x86_64 uses the `avant-<version>-windows-x64.zip` archive
or npm. Android, Termux, Windows ARM64 and musl/Alpine are not supported.

## Build from source without cloning

```bash
curl -fsSL https://raw.githubusercontent.com/Luna-Productions/AvanT-framework/main/install.sh \
  | sh -s -- --from-source --prefix "$HOME/.local"
```

This downloads the source tarball from GitHub and runs a Release CMake build. It
does not run `git clone`. Requirements are a C++20 compiler, CMake 3.20 or newer
and a working `tar`.

## Install options

```text
--prefix DIR       Install prefix. Default: $HOME/.local.
--version VERSION  Release version, or "main" for the latest source.
--from-source      Build from the source tarball instead of a release.
--release-only     Fail if a prebuilt release archive is unavailable.
--allow-unverified Explicitly allow a release without a usable checksum.
--verify           Check installed files against the install manifest.
--uninstall        Remove only files recorded by the install manifest.
--dry-run          Print selected URLs, paths or removals only.
--no-color         Accepted for compatibility; output is monochrome.
```

Environment overrides:

| Variable | Purpose |
| --- | --- |
| `AVANT_PREFIX` | Install prefix |
| `AVANT_VERSION` | Release version |
| `AVANT_REPO` | GitHub repository, default `Luna-Productions/AvanT-framework` |
| `AVANT_RELEASE_BASE_URL` | Release download base URL |
| `AVANT_SOURCE_BASE_URL` | Source archive base URL |
| `AVANT_TARBALL_URL` | Direct release archive URL |
| `AVANT_SOURCE_URL` | Direct source archive URL |
| `AVANT_JOBS` | Parallel build jobs for a source install |
| `AVANT_ALLOW_UNVERIFIED` | Set to `1` to opt into an unverified release |
| `AVANT_OS`, `AVANT_ARCH` | Override platform detection for testing or cross-target dry runs |
| `NO_COLOR` | Accepted for compatibility; output is monochrome |

## What gets installed

```text
<prefix>/bin/avant
<prefix>/include/avant/
<prefix>/lib/libavant_*.a
<prefix>/lib/cmake/AvanT/
<prefix>/share/avant/install-manifest
```

The manifest records the installed version, source URL and SHA-256 of every file.
It is used by `--verify` and `--uninstall`; it is not part of the C++ package.

The CMake package exports `AvanT::core`, `AvanT::hardware`, `AvanT::scheduler`,
`AvanT::runtime` and `AvanT::fabric`. The runtime target also carries the host-memory engine
and reservation implementation. A consumer can use:

```cmake
find_package(AvanT 0.3 REQUIRED)
target_link_libraries(my_app PRIVATE AvanT::runtime AvanT::fabric)
```

## Verify the install

```bash
avant --logo
avant version
avant doctor
avant fabric
avant plan --cpu-cores 2 --ram-mb 256
```

Or verify the recorded files and hashes without running the CLI:

```bash
./install.sh --verify --prefix "$HOME/.local"
```

A GPU request is intentionally infeasible in this milestone:

```bash
avant plan --cpu-cores 2 --ram-mb 256 --gpu-count 1 --vram-mb 1024
# exit code 2
```

## Checksums and release archives

Tagged releases publish:

```text
avant-linux-x86_64.tar.gz
avant-<version>-linux-x86_64.tar.gz
avant-macos-x86_64.tar.gz
avant-<version>-macos-x86_64.tar.gz
avant-macos-arm64.tar.gz
avant-<version>-macos-arm64.tar.gz
avant-windows-x64.zip
avant-<version>-windows-x64.zip
avant-framework-<version>.tgz
avant-framework-<platform>-<version>.tgz
SHA256SUMS
release-manifest.json
```

Each archive also has a `.sha256` file. The installer **fails closed** when the checksum file
is missing, empty, or cannot be checked because no SHA-256 tool is available. An unverified
release is accepted only with the explicit `--allow-unverified` flag or
`AVANT_ALLOW_UNVERIFIED=1`. Do not use that override in production.

`release-manifest.json` uses `avant.release/v1` and records the version, tag, commit, artifact
kind, inferred platform, size and SHA-256. It is generated from the actual release files.

The release workflow builds and tests Linux x86_64, macOS x86_64, macOS ARM64 and Windows
x86_64 artifacts. A macOS or Windows archive is a build artifact, not proof that every
platform discovery path has been runtime-verified in this environment. Linux ARM64 is not
currently published, and no Android or Termux support is claimed.

## Update, downgrade and uninstall

Re-running the installer updates to the latest release; pass `--version` to pin
or downgrade. The npm path uses `npm update -g avant-framework` and
`npm install -g avant-framework@<version>`.

```bash
./install.sh --uninstall --prefix "$HOME/.local"
```

The installer removes only files recorded in its manifest and refuses a prefix
without one. It does not remove unrelated files. If the prefix is shared with
other software, inspect the dry run first:

```bash
./install.sh --dry-run --uninstall --prefix "$HOME/.local"
```

If no manifest exists, remove only the AvanT-owned paths manually:

```bash
rm -rf "${AVANT_PREFIX:-$HOME/.local}/bin/avant"
rm -rf "${AVANT_PREFIX:-$HOME/.local}/include/avant"
rm -rf "${AVANT_PREFIX:-$HOME/.local}/lib/libavant_"*
rm -rf "${AVANT_PREFIX:-$HOME/.local}/lib/cmake/AvanT"
```
