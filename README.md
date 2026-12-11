<div align="center">

# AvanT

[![CI](https://github.com/Luna-Productions/AvanT-framework/actions/workflows/ci.yml/badge.svg)](https://github.com/Luna-Productions/AvanT-framework/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)
[![C++](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](CMakeLists.txt)
[![Python](https://img.shields.io/badge/python-3.9%2B-3776AB.svg)](pyproject.toml)
[![Version](https://img.shields.io/badge/version-0.5.0-informational.svg)](CHANGELOG.md)

**The AHNR artificial-hardware engine of the Luna Productions ecosystem.**

AvanT provides **AHNR — Artificial Hardware, Not Real**: computational hardware
created and managed through software rather than additional physical hardware.
It discovers the host that actually exists, models artificial CPUs, RAM, GPUs,
VRAM, storage profiles and interconnects, validates the configuration against
measured backing capacity, and executes workloads through real backends where a
backend exists.

AvanT is a C++20 engine with a versioned C ABI and official bindings for
Python, TypeScript, Rust and C#. It is not a Linux distribution, a
virtual-machine manager, a desktop environment or a cloud control plane.
**Angius**, a separate Rust project, owns the complete virtual-computer
environment and consumes AvanT through its C ABI.

Maintained by **Neko AI**.

<img src="docs/brand/avant-logo.svg" alt="AvanT logo" width="112" height="112" />

</div>

---

## Mission

AvanT is the engine responsible for modeling, configuring, constructing,
managing and exposing artificial computational resources:

- artificial CPU and processing-unit models;
- virtual CPU topology and worker-thread scheduling;
- artificial RAM and memory-space models;
- artificial GPU and VRAM models;
- storage profiles and virtual device definitions;
- resource allocation, accounting and overcommit policy;
- execution backends and capability reporting;
- language-independent APIs for external applications.

AvanT is **not** responsible for booting a guest OS, implementing a Linux
kernel, building a desktop environment, managing guest sessions or providing a
virtual-machine user interface. Those responsibilities belong to Angius.

## Why AvanT

AI and general compute tools often hide the boundary between measured hardware
and software-defined composition. AvanT keeps that boundary explicit:

- **Four capacity concepts, never mixed.** Physical host capacity, artificial
  guest-visible capacity, backing capacity and measured execution performance
  are reported separately.
- **Measured capacity first.** Host CPU, affinity, cgroup quotas and memory are
  discovered before any machine is built.
- **Explicit overcommit.** Artificial memory may exceed backing only through an
  explicit policy. Unbacked bytes are reported as `unavailable`, never silently
  allocated.
- **Honest acceleration claims.** A software GPU is reported as
  `software_emulation: true`. Host RAM is never reported as VRAM.
- **Real execution evidence.** CPU tensor kernels report wall time, CPU time,
  checksums and memory peaks. Nothing is inferred.
- **Versioned contracts and a versioned C ABI.** JSON reports and the native
  interface carry explicit schemas and ABI versions.

## What it is, and what it is not

| AvanT is | AvanT is not |
| --- | --- |
| The AHNR artificial-hardware engine | A Linux distribution or guest OS |
| A measured CPU discovery and host-memory engine | A Linux kernel or boot loader |
| A construction compiler for artificial CPU/GPU compositions | A desktop environment or VM user interface |
| A tensor and operation graph executor over host memory | A cloud provider, IaaS control plane or hosting platform |
| A versioned C ABI with Python, TypeScript, Rust and C# bindings | A command-line product |
| A source of versioned, inspectable JSON evidence | A benchmark that guarantees portable performance |

> **Capacity boundary:** AvanT does not create CPUs, GPUs, RAM or VRAM through
> software. It measures what exists, models what can be composed, and reports
> exactly which parts execute on the host CPU. Simulated or unavailable capacity
> is never presented as measured hardware.

## Current status

The repository is at the **0.5.0 hardening and measurement** milestone. The discontinued CLI
and its npm/shell distribution surface have been removed. The native library,
Python, TypeScript, Rust and C# bindings, the C ABI and JSON contracts remain.

| Area | Status | Evidence |
| --- | --- | --- |
| C++20 build, CMake presets, install rules | **Implemented** | `CMakeLists.txt`, `CMakePresets.json` |
| Linux CPU/RAM, affinity, cgroup and CPU-feature discovery | **Implemented** | `avant.capabilities/v1`, unit tests |
| macOS and Windows discovery branches | **Implemented, CI-verified** | Platform CI jobs |
| Host-memory engine with alignment and accounting | **Implemented** | `HostMemoryEngine`, unit tests |
| CPU matrix runtime with timeout and cancellation | **Implemented** | `avant.execution/v1`, unit tests |
| Tensor compute engine and workload graphs | **Implemented** | `avant.workload/v1`, `avant.workload-execution/v1` |
| Artificial hardware construction engine | **Implemented for CPU-backed devices** | `avant.architecture/v1`, `avant.compiled/v1` |
| AHNR machine specification and capacity accounting | **Implemented** | `avant.ahr/v1`, `avant.ahr-validation/v1`, `avant.ahr-build/v1` |
| Software GPU with explicit emulation provenance | **Implemented, CPU-backed** | `software_emulation: true` |
| Versioned C ABI for Angius | **Implemented** | `include/avant/capi/avant.h`, C and Rust fixtures |
| Official Python bindings | **Implemented on Linux x86_64** | compiled pybind11 extension, `python/tests` |
| TypeScript, Rust and C# bindings | **Implemented, tested on Linux x86_64** | C ABI wrappers in `bindings/`, language test suites |
| Physical GPU discovery | **Implemented, read-only** | `avant.hardware-gpu/v1`, Linux sysfs |
| Reproducible CPU performance baseline | **Implemented, measured on Linux x86_64** | `benchmarks/reference/`, `docs/performance.md` |
| Android arm64 host support | **Cross-build only, not supported** | `docs/android-portability.md` |
| GPU execution, CUDA/HIP/Vulkan/SYCL and passthrough | **Unavailable** | rejected with reasons |
| Device memory, pinned memory and peer memory | **Unavailable by design** | reported with zero capacity |
| Storage backing | **Unavailable** | declarative profiles only |
| Distributed artificial capacity | **Research required** | no multi-node transport or scheduler |
| 1.0 readiness | **Not yet; gates documented** | [docs/readiness-1.0.md](docs/readiness-1.0.md) |

## Consume AvanT

### C++

```cmake
find_package(AvanT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE AvanT::ahr AvanT::construction)
```

```cpp
#include "avant/ahr/machine.hpp"

auto spec = avant::ahr::parse_machine_spec(document);
if (!spec.ok()) {
  return spec.status();
}
auto build = avant::ahr::build_machine(spec.value());
if (!build.ok() || !build.value().accepted) {
  return avant::Status(avant::StatusCode::invalid_argument,
                       "AHNR machine rejected");
}
avant::DeviceExecutionRequest request;
request.matrix_size = 32;
auto report = avant::ahr::execute_machine(build.value(), request);
```

### C ABI (for Angius and other native consumers)

```cmake
find_package(AvanT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE AvanT::capi)
```

```c
#include "avant/capi/avant.h"

avant_engine* engine = NULL;
avant_error error = {.struct_size = sizeof(error),
                     .abi_version = AVANT_CAPI_ABI_VERSION};
avant_engine_create(&engine, &error);
```

See [docs/c-abi.md](docs/c-abi.md) for ownership, version negotiation and the
complete function list.

### Python

```bash
python -m pip install .
```

```python
import avant

spec = avant.parse_ahr_machine(document)
build = avant.build_ahr_machine(spec)
report = avant.execute_ahr_machine(build, "matmul", "uint64", 32, 1, 0)
```

See [docs/python.md](docs/python.md).

### TypeScript

```bash
# from a checkout; the package is not published to npm yet
npm ci --prefix bindings/typescript
npm install ./bindings/typescript
```

```ts
import { AvantEngine } from '@luna-productions/avant';

const engine = AvantEngine.create();
const build = engine.buildAhr(document);
if (build.machine) {
  console.log(build.machine.execute('matmul', 'uint64', 8, 1, 0));
}
```

The package uses Koffi FFI and calls the C ABI directly. See
[bindings/typescript/README.md](bindings/typescript/README.md).

### Rust

```rust
use avant::Engine;

let engine = Engine::new()?;
let build = engine.build_ahr(document)?;
if let Some(machine) = build.machine {
    println!("{}", machine.execute("matmul", "uint64", 8, 1, 0)?);
}
# Ok::<(), avant::Error>(())
```

See [bindings/rust/README.md](bindings/rust/README.md).

### C#

```csharp
using AvanT;

using var engine = AvantEngine.Create();
var build = engine.BuildAhr(document);
if (build.Machine is { } machine)
{
    using (machine)
    {
        Console.WriteLine(machine.Execute("matmul", "uint64", 8, 1, 0));
    }
}
```

See [bindings/csharp/README.md](bindings/csharp/README.md).

## AHNR at a glance

```text
avant.ahr/v1 machine document
  -> parse_machine_spec
  -> validate_machine_spec  (measured host + explicit overcommit policy)
  -> build_machine          (derive backed architecture, compile, report)
  -> execute_machine        (measured execution on the real backend)
```

The capacity report separates:

- `host` — measured physical capacity;
- `artificial` — guest-visible vCPUs, RAM and VRAM;
- `backed` — what the host can actually support;
- `unavailable` — configured capacity that has no backing;
- `execution` — the real backend and whether it is software emulation.

See [docs/ahr-engine.md](docs/ahr-engine.md).

## Repository layout

| Path | Purpose |
| --- | --- |
| `include/avant/` | Public C++ headers, including `ahr/` and `capi/avant.h` |
| `src/` | Engine implementation by module |
| `python/` | pybind11 bindings and Python tests |
| `bindings/` | TypeScript, Rust and C# bindings over the C ABI |
| `tests/` | Unit tests, C ABI consumer, Rust fixture and JSON fixtures |
| `docs/` | Architecture, contracts, decisions and guides |
| `benchmarks/` | Reproducible CPU measurement harness |

## Documentation

- [Architecture](docs/architecture.md) — modules, capacity model, C ABI and Angius boundary.
- [AHNR engine](docs/ahr-engine.md) — machine document, validation and capacity reports.
- [C ABI](docs/c-abi.md) — native integration contract.
- [API contracts](docs/api-contracts.md) — versioned JSON schemas.
- [Compatibility](docs/compatibility.md) — API, schema, lifetime and thread-safety policy.
- [1.0 readiness](docs/readiness-1.0.md) — release gates.
- [Language bindings](bindings/README.md) — TypeScript, Rust and C# wrappers.
- [Decisions](docs/decisions/) — architecture decision records.

## Build and test

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

The C ABI Rust fixture runs as part of CTest when `cargo` is installed. The
language binding suites run against the built native library:

```bash
AVANT_CAPI_LIB_DIR="$PWD/build/dev" cargo test --manifest-path bindings/rust/Cargo.toml
npm ci --prefix bindings/typescript
AVANT_CAPI_LIB_DIR="$PWD/build/dev" npm test --prefix bindings/typescript
AVANT_CAPI_LIB_DIR="$PWD/build/dev" \
  dotnet run --project bindings/csharp/AvanT.Tests/AvanT.Tests.csproj -c Release
```

The Python extension is built with:

```bash
cmake --preset python -Dpybind11_DIR="$(python -m pybind11 --cmakedir)"
cmake --build --preset python
```

## Non-goals

- Creating physical CPUs, GPUs, RAM or VRAM.
- Implementing a Linux distribution, kernel, boot loader or desktop session.
- Managing guest operating-system sessions.
- Providing a command-line product.
- Becoming a cloud provider, IaaS control plane, hosting platform or billing system.
- Reporting host RAM as VRAM or software emulation as physical acceleration.

## License

Apache-2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
