# AvanT TypeScript binding

TypeScript/Node.js bindings over the AvanT C ABI. The package uses
[Koffi](https://koffi.dev/) for FFI, so it does not build a Node native addon and
does not invoke a subprocess.

## Build the native library first

```bash
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAVANT_BUILD_TESTS=ON
cmake --build build/dev
```

The wrapper searches `AVANT_CAPI_LIB_DIR`, `AVANT_LIBRARY_PATH`, the current
directory and the repository's `build/dev`, `build/release` and `build/werror`
directories. Set `AVANT_CAPI_LIB_DIR` to the directory or
`AVANT_LIBRARY_PATH` to the file when consuming an installed AvanT:

```bash
AVANT_CAPI_LIB_DIR=/opt/avant/lib npm test --prefix bindings/typescript
```

The native library must be on the platform loader path as well; setting
`LD_LIBRARY_PATH`/`DYLD_LIBRARY_PATH`/`PATH` is the usual option.

## Use

From a checkout:

```bash
npm ci --prefix bindings/typescript
npm install ./bindings/typescript
```

```ts
import { AvantEngine } from '@luna-productions/avant';

const engine = AvantEngine.create();
try {
  const capabilities = engine.capabilities();
  console.log(capabilities.logicalCores);

  const validation = engine.validateAhr(document);
  const build = engine.buildAhr(document);

  if (build.machine) {
    const machine = build.machine;
    try {
      console.log(machine.execute('matmul', 'uint64', 8, 1, 0));
    } finally {
      machine.dispose();
    }
  } else {
    console.error(build.reportJson);
  }
} finally {
  engine.dispose();
}
```

`buildAhr` returns `AhrBuildResult`. A rejected machine is not an exception when
the C ABI produced a report: `accepted` is false, `machine` is null and
`reportJson` contains `avant.ahr-build/v1`. Malformed documents and invalid
requests throw `AvantError` with the native `AvantStatus`.

## Test

```bash
npm ci --prefix bindings/typescript
AVANT_CAPI_LIB_DIR="$PWD/build/dev" npm test --prefix bindings/typescript
```

The test suite covers ABI/version discovery, measured capabilities, AHNR
validation/build/execution, rejected machines, malformed documents and disposed
handles.

## Limits

The binding is ABI version 1 and is tested on Linux x86_64 with Node.js 24.
Koffi supports Linux, macOS and Windows, but this repository does not yet run
the TypeScript suite on every platform. The package is source-distributed in
this repository and is not published to npm yet. The binding does not add
thread-safety guarantees beyond the C ABI.
