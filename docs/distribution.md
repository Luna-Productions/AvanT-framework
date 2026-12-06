# Distribution and developer access

AvanT is a native C++20 framework. Distribution must make the existing native `avant`
executable easy to obtain without replacing it with a JavaScript launcher, a
subprocess wrapper or a container imitation. This document records the audit,
the alternatives considered, the selected architecture, its security model and
the limits of what has actually been validated.

## 1. Repository audit

The repository already had a strong native foundation:

| Area | Current state |
| --- | --- |
| Language and build | C++20, CMake 3.20+, `dev` and `release` presets |
| Native CLI | `tools/avant/main.cpp`; `avant doctor`, `fabric`, `hardware`, `construct`, `execute`, `evolve`, `plan`, `run`, `version`, `completion` |
| Install rules | CMake installs `bin/avant`, public headers, static libraries and `AvanTConfig.cmake` |
| C++ package | `find_package(AvanT CONFIG REQUIRED)` with `AvanT::core`, `AvanT::hardware`, `AvanT::scheduler`, `AvanT::runtime`, `AvanT::fabric`, `AvanT::device`, `AvanT::construction` and `AvanT::evolution` |
| Existing installer | `install.sh` downloads a GitHub release archive, verifies a `.sha256`, or builds a source tarball with CMake |
| Existing release CI | Tag workflow builds Linux x86_64, macOS x86_64 and macOS ARM64 archives |
| Existing CI | Linux GCC, Linux Clang, ASan/UBSan, macOS and Windows builds and tests |
| Tests | 72 CTest cases plus a CMake package consumer |
| Version source | `CMakeLists.txt` and `include/avant/version.hpp` both declare `0.3.0` |

The audit found these distribution gaps:

- No npm or `npx` entry point, despite npm being the default developer workflow for many teams.
- No official Python interface for applications that use the native framework.
- No Windows release artifact and no Windows npm package.
- Linux ARM64 was detected by the installer but no release artifact existed.
- The installer had no install manifest, verification command or clean uninstall command.
- Release metadata was limited to per-asset checksums; there was no machine-readable release
  manifest and no release test for the npm path.
- The release workflow built artifacts with tests disabled, so a tag could publish a binary that
  had not passed the repository test suite on that runner.

## 2. Alternatives evaluated

| Approach | Strengths | Costs and risks | Decision |
| --- | --- | --- | --- |
| npm package that downloads a binary on first run | Small package; one package for all platforms | Network and checksum logic in the launcher; first-run failures; caching and offline behavior; a postinstall download is a supply-chain risk | Rejected as the primary path |
| npm package with platform-specific optional dependencies | npm handles platform selection, versions, integrity, updates and removal; no runtime download; native binary remains the implementation | Several packages to publish; unsupported platforms need a clear error; package size includes the native binary | **Selected** |
| `install.sh` plus GitHub release archives | Works without Node; no package registry; good for servers and air-gapped mirrors | Unix-only shell; less familiar to some developers; checksum trust depends on GitHub release integrity | **Retained as fallback** |
| Homebrew, apt, dnf, Scoop, Chocolatey | Familiar native package managers | A tap/formula or repository per ecosystem; review and release maintenance; slower iteration | Future, not in this foundation |
| vcpkg or Conan | Natural for C++ library consumers | Adds a second package definition and registry maintenance; the CMake package already serves C++ consumers | Future, after demand is measured |
| Docker image | Reproducible environment | Adds a container runtime; poor fit for invoking the CLI in an existing host toolchain | Not a primary distribution method |
| Wrapper-only language package (pip, cargo, gem) | Convenient for one community | A subprocess or reimplementation would misrepresent the native framework and duplicate behaviour | Rejected as a replacement |
| Compiled native language bindings (pybind11) | Direct access to the C++ objects, no subprocess, no duplicate implementation | Per-interpreter wheels and platform build coverage; ABI and lifetime rules must be documented | **Selected for Python** |
| Static binaries only, no package metadata | Simple | No version discovery, update or removal UX; weak fit for developer tooling | Rejected as the only path |

The selected mix is intentionally small:

1. **npm platform packages** for the common developer path (`npx avant-framework`,
   `npm install -g avant-framework`).
2. **`install.sh` and GitHub release archives** for environments without Node.
3. **A Python wheel with compiled pybind11 bindings** for Python applications
   that call the native framework directly.
4. **CMake package export** for C++ projects that consume AvanT as a library.

No path requires an external platform or control plane. AvanT remains independently
installable, executable and updatable.

## 3. Chosen architecture

### npm package family

The main package is `avant-framework`. It contains only a launcher and package metadata. It
declares platform packages as `optionalDependencies`:

| npm package | Platform | Native file |
| --- | --- | --- |
| `avant-framework-linux-x64` | Linux x86_64, glibc | `bin/avant` |
| `avant-framework-linux-arm64` | Linux ARM64, glibc | `bin/avant` |
| `avant-framework-darwin-x64` | macOS x86_64 | `bin/avant` |
| `avant-framework-darwin-arm64` | macOS ARM64 | `bin/avant` |
| `avant-framework-win32-x64` | Windows x86_64 | `bin/avant.exe` |

The launcher:

- resolves the platform package installed by npm;
- checks that the native executable exists;
- starts it with inherited standard input, output and error;
- propagates the native exit code and signal behavior;
- never uses a shell, `eval` or a runtime download.

`AVANT_BINARY` is an explicit development override. It is not used by a normal npm install.

The platform packages have `os`, `cpu` and (on Linux) `libc: ["glibc"]` constraints. npm will
not install the wrong package silently. Unsupported platforms receive a message naming the
supported targets and pointing to the source installer.

### Python wheel

`pyproject.toml` builds an `avant` wheel with scikit-build-core and pybind11. The
wheel contains the compiled `avant._avant` extension and the typed Python
package. It does not contain the native CLI, headers or static libraries; those
remain separate distribution paths. The extension links the same static AvanT
targets as the C++ API and exposes discovery, architecture compilation, tensors,
workload execution and evolution.

The wheel is currently built and tested on Linux x86_64 for CPython 3.12 and
3.13. macOS and Windows wheels are not yet part of the release matrix. The
source distribution builds with the same CMake project on platforms that meet
the native requirements. PyPI publication is not claimed by this document.

### GitHub release archives and installer

`install.sh` remains the no-Node path. It:

- selects `avant-<version>-<os>-<arch>.tar.gz` or the stable alias;
- verifies a `.sha256` before extraction and fails closed;
- extracts only into a temporary directory;
- installs into the chosen prefix;
- writes `share/avant/install-manifest` with the version, source and SHA-256 of every installed
  file;
- supports `--verify` and `--uninstall` against that manifest.

The installer supports Linux and macOS. Windows users use npm or the Windows `.zip` release
archive. Android/Termux and musl/Alpine are not claimed.

### Release metadata

Tagged releases publish:

- versioned and stable native archives;
- `.sha256` sidecars;
- npm tarballs for the platform packages and the main launcher;
- a Linux CPython wheel and source distribution for the Python bindings;
- `SHA256SUMS`;
- `release-manifest.json` using `avant.release/v1`.

The manifest records the version, tag, commit, artifact kind, inferred platform, size and
SHA-256. It is generated from the actual files after they are downloaded together, not from
a template.

## 4. Installation lifecycle

### npm

```bash
npx avant-framework doctor
npx avant-framework@0.3.0 version
npm install -g avant-framework
npm update -g avant-framework
npm uninstall -g avant-framework
```

npm owns version selection, global or local installation, update, downgrade and removal. A
local project can pin a version in `package.json`. `npx` can run a one-off version without a
permanent install. The native binary remains at the package path selected by npm; the
launcher does not copy or mutate it.

### Installer

```bash
# install or update to the latest release
curl -fsSL https://raw.githubusercontent.com/Luna-Productions/AvanT-framework/main/install.sh | sh

# pin or downgrade
curl -fsSL .../install.sh | sh -s -- --version 0.3.0

# verify installed files against the manifest
./install.sh --verify --prefix "$HOME/.local"

# remove only files recorded by the manifest
./install.sh --uninstall --prefix "$HOME/.local"
```

Re-running the installer is the update and downgrade mechanism. A different prefix can hold a
different version. `--dry-run` prints the selected URL, verification URL, install target or
removal list without changing the filesystem. During an update, files recorded by the previous
manifest but absent from the new archive are removed before the new manifest is written.

The installer writes the manifest only after the copy completes. If an installation is
interrupted, rerun it; `--verify` reports missing or modified files. The copy itself is not a
single atomic transaction, so a prefix shared with unrelated software should be inspected
before uninstalling. `--uninstall` refuses a prefix without an AvanT manifest.

AvanT does not write user configuration in the install prefix. Updates remove files that were
in the previous manifest but are absent from the new archive, preserve unrelated files, and
write the new manifest last. Installer work happens in a temporary directory removed by its
exit trap; npm owns its own cache and package lifecycle.

### CMake consumers

```bash
cmake --install build/release --prefix /opt/avant
```

```cmake
find_package(AvanT 0.3 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE AvanT::runtime AvanT::fabric)
```

## 5. Security model

- **Transport:** GitHub and npm use TLS. The installer uses `curl -fsSL` and fails on HTTP
  errors.
- **Integrity:** release archives have SHA-256 sidecars; the installer verifies before
  extraction and fails closed on a missing, empty or mismatched checksum. The only override is
  the explicit `--allow-unverified` flag or `AVANT_ALLOW_UNVERIFIED=1`.
- **npm integrity:** npm records and verifies the tarball integrity hash. Platform packages
  contain the native binary; there is no install-time download or postinstall script.
- **Execution:** the launcher uses `spawn` with an argument array and `stdio: "inherit"`. It
  does not invoke a shell. `AVANT_BINARY` is an explicit user-controlled override.
- **Extraction:** archives are extracted into a private temporary directory. The installer
  checks that `bin/avant` exists before copying.
- **Manifest safety:** verification and uninstallation reject absolute paths and `..` path
  components in the manifest.
- **Publishing:** npm publication runs in a protected `npm` environment and requires
  `NPM_TOKEN`; GitHub release publication uses the tag workflow with `contents: write`.

Checksums provide integrity, not independent authenticity. A compromised GitHub release or npm
account could publish a different artifact with a matching checksum. Future work should add
Sigstore/cosign signatures or SLSA provenance for the native archives, and an SBOM. npm
publishing is configured with `--provenance` when the token and public repository support it.

## 6. Release and publishing workflow

`.github/workflows/release.yml` runs on tags matching `v*`:

1. Build and test Release binaries on Linux x86_64, macOS x86_64, macOS ARM64 and Windows
   x86_64.
2. Run `ctest` on each build before packaging.
3. Create stable and versioned archives and `.sha256` sidecars.
4. Generate npm platform packages and pack the main launcher.
5. Publish a GitHub release with archives, npm tarballs, `SHA256SUMS` and
   `release-manifest.json`.
6. Publish npm packages only when the protected `npm` environment is approved and
   `NPM_TOKEN` is configured. Platform packages are published before the main launcher.

`scripts/package-npm.mjs` refuses to build a package when the requested version differs from
`CMakeLists.txt` or `include/avant/version.hpp`. This prevents a tag from silently publishing
a package with mismatched native artifacts.

A stable tag such as `v0.3.0` publishes npm packages with the `latest` dist-tag and a normal
GitHub release. A prerelease tag such as `v0.4.0-rc.1` publishes with the `next` dist-tag and a
GitHub prerelease. The installer can pin either tag with `--version`. Development source builds
use `--version main` or `--from-source`.

No release has been published from this working session. The workflow and packaging code are
implemented; the first tagged run and the first npm publication still require maintainer
authorization and credentials.

## 7. Platform status

| Environment | GitHub archive | npm package | Validation status |
| --- | --- | --- | --- |
| Linux x86_64, glibc | Yes | Yes | Installer and npm package executed locally; CI build/tests |
| macOS x86_64 | Yes | Yes | CI build/tests; release packaging configured |
| macOS ARM64 | Yes | Yes | CI build/tests; release packaging configured |
| Windows x86_64 | `.zip` | Yes | CI build/tests; release packaging configured |
| Linux ARM64, glibc | Planned | Package name reserved; not published | Not release-validated |
| Windows ARM64 | No | No | Unsupported |
| Android / Termux | No | No | Unsupported; clear error |
| musl / Alpine | No | No | Unsupported; glibc is required by the Linux packages |

“Configured” means the build and packaging path exists. It is not a claim that the artifact was
executed on that platform in this session. Only the status column records actual validation.

## 8. Tests and evidence

`tests/install/test_distribution.sh` is run in CI and covers:

- installation of a real native release archive produced by `cmake --install`, followed by
  native discovery JSON, manifest verification and uninstall;
- a fake release archive for manifest creation, unrelated-file preservation and clean uninstall;
- checksum mismatch and missing-checksum failures, including the explicit unverified override;
- unsupported operating-system rejection;
- generation of the real npm platform package from the built native `avant` binary;
- `npm pack`, installation of both tarballs into a clean project, `npx` execution, and a
  temporary global install followed by `npm uninstall`;
- preservation of JSON output and the native exit code (`evolve` exits `2` for an
  unsupported operation);
- clear failure for an unsupported npm platform and the `AVANT_BINARY` override.

The fake release archive tests installer control flow; it is not a native performance or
platform test. The npm test uses the actual native binary produced by the local build. Native
regression tests remain in CTest.

## 9. Limitations and future work

- Linux ARM64 release artifacts are not published yet. The npm target is defined so the
  platform can be added without redesign, but it is not claimed as supported.
- Windows ARM64, Android, Termux and musl/Alpine are unsupported.
- The installer copy is not transactional; the manifest and verification make recovery
  observable but do not roll back a partially copied tree.
- Native archives are checksum-verified but not signed. npm provenance is configured; native
  artifact signing and an SBOM are future work.
- Homebrew, apt, dnf, Scoop, Chocolatey, vcpkg and Conan are not implemented. They should be
  added only after measuring demand and assigning maintenance ownership.
- There is no self-update command in the native CLI. npm and the installer are the update
  mechanisms, so the native CLI does not need network or package-manager code.
