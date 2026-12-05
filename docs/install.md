# Install AvanT

AvanT can be installed without cloning the repository. The installer downloads a
prebuilt release archive when one is available. If no archive exists for the host,
it downloads the source tarball and builds a Release install with CMake. After a successful
interactive install it prints the monochrome AvanT ASCII mark. The installer never emits ANSI
color, including in errors and warnings.

## Quick install

```bash
curl -fsSL https://raw.githubusercontent.com/g3stavo73/AvanT-framework/main/install.sh | sh
```

The default prefix is `$HOME/.local`. Add `$HOME/.local/bin` to `PATH`:

```bash
export PATH="$HOME/.local/bin:$PATH"
avant version
avant doctor
```

## Pin a version

```bash
curl -fsSL https://raw.githubusercontent.com/g3stavo73/AvanT-framework/main/install.sh \
  | sh -s -- --version 0.3.0
```

The installer looks for `avant-0.3.0-<os>-<arch>.tar.gz` on the matching GitHub
release. Supported release targets are Linux x86_64, macOS x86_64 and macOS arm64.

## Build from source without cloning

```bash
curl -fsSL https://raw.githubusercontent.com/g3stavo73/AvanT-framework/main/install.sh \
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
--dry-run          Print the selected URLs and install path only.
--no-color         Accepted for compatibility; output is monochrome.
```

Environment overrides:

| Variable | Purpose |
| --- | --- |
| `AVANT_PREFIX` | Install prefix |
| `AVANT_VERSION` | Release version |
| `AVANT_REPO` | GitHub repository, default `g3stavo73/AvanT-framework` |
| `AVANT_RELEASE_BASE_URL` | Release download base URL |
| `AVANT_SOURCE_BASE_URL` | Source archive base URL |
| `AVANT_TARBALL_URL` | Direct release archive URL |
| `AVANT_SOURCE_URL` | Direct source archive URL |
| `AVANT_JOBS` | Parallel build jobs for a source install |
| `AVANT_ALLOW_UNVERIFIED` | Set to `1` to opt into an unverified release |
| `NO_COLOR` | Accepted for compatibility; output is monochrome |

## What gets installed

```text
<prefix>/bin/avant
<prefix>/include/avant/
<prefix>/lib/libavant_*.a
<prefix>/lib/cmake/AvanT/
```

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
SHA256SUMS
```

Each archive also has a `.sha256` file. The installer **fails closed** when the checksum file
is missing, empty, or cannot be checked because no SHA-256 tool is available. An unverified
release is accepted only with the explicit `--allow-unverified` flag or
`AVANT_ALLOW_UNVERIFIED=1`. Do not use that override in production.

The release workflow builds Linux and macOS archives. A macOS archive is a build artifact, not
proof that every macOS discovery path has been runtime-verified. Linux ARM64 is not currently
published, and no Android support is claimed.

## Uninstall

The installer does not write outside the selected prefix. Remove the files with:

```bash
rm -rf "${AVANT_PREFIX:-$HOME/.local}/bin/avant"
rm -rf "${AVANT_PREFIX:-$HOME/.local}/include/avant"
rm -rf "${AVANT_PREFIX:-$HOME/.local}/lib/libavant_"*
rm -rf "${AVANT_PREFIX:-$HOME/.local}/lib/cmake/AvanT"
```

Remove only the paths that belong to AvanT if the prefix is shared with other
software.
