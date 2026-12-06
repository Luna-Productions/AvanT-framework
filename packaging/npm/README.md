# AvanT for npm

This package is a thin launcher for the native AvanT C++ executable. It does not
reimplement AvanT and it does not download code at install time.

```bash
# run without a global install
npx avant-framework doctor
npx avant-framework hardware profiles

# install the command globally
npm install -g avant-framework
avant version
```

The package installs one platform-specific optional dependency containing the
native binary:

| npm target | Native package | Status |
| --- | --- | --- |
| Linux x86_64 (glibc) | `avant-framework-linux-x64` | Executed locally; release configured |
| Linux ARM64 (glibc) | `avant-framework-linux-arm64` | Defined; not published yet |
| macOS x86_64 | `avant-framework-darwin-x64` | CI build/test; release configured |
| macOS ARM64 | `avant-framework-darwin-arm64` | CI build/test; release configured |
| Windows x86_64 | `avant-framework-win32-x64` | CI build/test; release configured |

Unsupported platforms fail with a clear message and a link to the source
installer. Android/Termux, Windows ARM64 and musl/Alpine are not currently
supported by the npm packages.

## Version selection

```bash
npm install -g avant-framework@0.3.0
npm update -g avant-framework
npm uninstall -g avant-framework
```

`npx avant-framework@0.3.0` runs a specific version without a permanent install.
The native binary keeps its normal standard output, standard error, exit codes
and signal behavior.

## Native CLI

All functionality is implemented by the `avant` binary:

```bash
avant doctor
avant fabric --json
avant hardware execute --spec architecture.json --matrix-size 32
avant evolve --workload inference --matrix-size 128
```

The launcher only resolves the platform package and replaces itself with the
native process. `AVANT_BINARY=/path/to/avant` can point the launcher at a local
development build; it is intended for testing and custom builds.

See <https://github.com/Luna-Productions/AvanT-framework/blob/main/docs/distribution.md>
for the full distribution design and <https://github.com/Luna-Productions/AvanT-framework>
for source builds, CMake packages and GitHub release archives.
