<div align="center">

# AvanT

[![CI](https://github.com/g3stavo73/AvanT-framework/actions/workflows/ci.yml/badge.svg)](https://github.com/g3stavo73/AvanT-framework/actions/workflows/ci.yml)

**AvanT Compute Framework**

An independent C++ framework for discovering, constructing, measuring and evolving
artificial computing architectures for AI workloads.

Maintained by **Neko AI**.

<img src="docs/brand/avant-logo.svg" alt="AvanT logo" width="120" height="120" />

</div>

> **Capacity boundary:** AvanT does not create physical CPUs, GPUs, RAM or VRAM through
> software. It measures and models resources that exist, then composes software-defined
> devices over that measured capacity and executes on them. A logical or constructed device
> is not additional physical capacity. Host RAM is never reported as VRAM. Simulated results
> are never reported as measured hardware performance.

## Status

This repository is at the **0.3.0 artificial compute fabric** milestone plus an unreleased
AI-native artificial hardware foundation, construction engine and experimental Architectural
Evolution Engine: a versioned device model, operation registry, hardware profiles, builder
validation, `avant.architecture/v1` composition, software-defined CPU and software-GPU devices,
measured candidate comparison, and an inspection/execution CLI. It contains a tested
capability-discovery, feasibility, logical-fabric and CPU execution core, not a complete
compute runtime or distributed system.

Distribution is available through npm/npx and checksum-verified GitHub release archives. The
npm install/execute path has been run on Linux x86_64; macOS and Windows build/test paths are
in CI, and release packaging for those platforms is configured in the tag workflow. See
[docs/distribution.md](docs/distribution.md) for the platform matrix.

| Area | Status | Current evidence |
| --- | --- | --- |
| C++20 build, CMake presets, install rules | **Verified and implemented** | `CMakeLists.txt`, `CMakePresets.json` |
| npm/npx distribution, installer lifecycle, release manifest | **Implemented; Linux x86_64 npm path executed** | `packaging/npm/`, `install.sh`, `scripts/`, `tests/install/` |
| Core status/result/time primitives | **Verified and implemented** | `include/avant/core/`, tests |
| Linux host CPU/RAM and effective cgroup discovery | **Verified and implemented** | `src/hardware/`, cgroup fixtures and tests |
| cgroups v1/v2, CPU quota, affinity and effective memory | **Verified and implemented on Linux** | `avant doctor --json`, unit fixtures |
| macOS and Windows native discovery | **Implemented, not verified in this environment** | Platform branches; requires CI/hardware runs |
| Versioned capability report (JSON) | **Verified and implemented** | `avant doctor --json`, tests |
| Workload/framework registry and CPU/RAM feasibility | **Verified and implemented** | `avant plan`, `avant.request/v1`, tests |
| CPU matrix-multiply execution with cancellation/timeout | **Verified and implemented** | `avant run --timeout-ms`, tests |
| Process-local CPU/RAM reservations | **Verified and implemented** | `ReservationBook`, RAII release tests |
| Host-memory engine with alignment and accounting | **Verified and implemented** | `HostMemoryEngine`, tests |
| Measured artificial compute fabric | **Verified and implemented** | `avant fabric`, `avant.fabric/v1`, tests |
| Artificial device model | **Verified and implemented for CPU** | `avant hardware`, `avant.device/v1`, tests |
| AI operation registry | **Implemented; one executable operation** | `matmul` on CPU; attention/reduction/element-wise are proposed |
| Hardware profiles and builder | **Implemented for CPU-valid profiles** | `avant.profile/v1`, `avant.build/v1`; training and fine-tuning rejected without a GPU |
| Artificial hardware construction engine | **Implemented for CPU-backed devices** | `avant.architecture/v1`, `avant.compiled/v1`, `avant hardware construct` / `execute` |
| Artificial software GPU | **Implemented as CPU-backed software execution** | `software_emulation: true`; no VRAM or GPU acceleration claimed |
| Architectural Evolution Engine | **Experimental** | `avant evolve`, `avant.evolution/v1`; rule-based candidates, real measured execution and selection |
| Physical GPU discovery and execution | **Proposed** | `gpu:0` is unavailable; no real backend or hardware tests |
| Pinned, device, unified and peer memory | **Unavailable by design** | Reported as unavailable with zero capacity |
| Profiler and compute builder | **Partially implemented** | Construction engine compiles software devices; profiler remains proposed |
| C ABI and local daemon | **Proposed** | Contract sketch in `docs/api-contracts.md` |
| Distributed artificial capacity and execution | **Research required** | No multi-node capacity, topology, remote memory or distributed execution implementation |
| Creating physical compute capacity | **Not feasible under the project assumptions** | Explicitly out of scope |

The capability report names the GPU backend as unavailable. A GPU request is rejected
with an explanation rather than being silently accepted.

## Install without cloning

### npm / npx

```bash
npx avant-framework doctor
npm install -g avant-framework
avant hardware profiles
```

The npm package is a thin launcher for the native executable. It installs a
platform-specific optional dependency and performs no download at install time.
Pin a version with `npx avant-framework@0.3.0` or
`npm install -g avant-framework@0.3.0`.

### Installer

```bash
curl -fsSL https://raw.githubusercontent.com/g3stavo73/AvanT-framework/main/install.sh | sh
```

The installer prefers a published release archive and falls back to a source
tarball with a Release CMake build. It installs to `$HOME/.local` by default and
records every installed file in a manifest, enabling `--verify` and
`--uninstall`. Pin a version with `| sh -s -- --version 0.3.0` or build
explicitly with `--from-source`.

See [docs/install.md](docs/install.md) for the lifecycle and
[docs/distribution.md](docs/distribution.md) for the npm package family,
platform support matrix, release manifest and security model.

## Quick start from a checkout

Requirements: a C++20 compiler and CMake 3.20 or newer. Ninja is recommended.

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Run the measured capability report:

```bash
./build/dev/avant doctor
./build/dev/avant doctor --json
```

See [docs/cli.md](docs/cli.md) for command help, JSON errors, exit codes and shell completion.

Inspect the logical AI fabric backed by measured physical capacity:

```bash
./build/dev/avant fabric
./build/dev/avant fabric --json
./build/dev/avant fabric create --spec tests/fixtures/hardware-v1.json --json
```

Inspect artificial devices, operations and hardware profiles:

```bash
./build/dev/avant hardware
./build/dev/avant hardware --json
./build/dev/avant hardware --spec tests/fixtures/hardware-v1.json --json
./build/dev/avant hardware profiles --json
./build/dev/avant hardware build --profile inference --json
```

Construct and execute a software-defined artificial device:

```bash
./build/dev/avant hardware construct --spec tests/fixtures/architecture-cpu-v1.json
./build/dev/avant hardware execute --spec tests/fixtures/architecture-cpu-v1.json --matrix-size 32 --json
./build/dev/avant hardware execute --spec tests/fixtures/architecture-software-gpu-v1.json --matrix-size 32
```

The software GPU executes through the CPU backend and is reported as software emulation,
never as physical GPU acceleration. See [docs/construction-engine.md](docs/construction-engine.md).

Compare constructed architectures with real local measurements:

```bash
./build/dev/avant evolve --workload inference --matrix-size 128
./build/dev/avant evolve --workload inference --matrix-size 128 --json
./build/dev/avant evolve --workload attention --operation attention --matrix-size 64
```

The evolution engine is experimental. It generates a small rule-based candidate space,
constructs and executes every executable candidate, and selects the fastest measured result.
It does not claim that the winner is universally optimal, and it does not turn CPU-backed
software execution into GPU performance. See
[docs/evolution-engine.md](docs/evolution-engine.md) and
[docs/artificial-computing-architecture.md](docs/artificial-computing-architecture.md).

Evaluate a CPU/RAM request against the current host:

```bash
./build/dev/avant plan --cpu-cores 4 --ram-gb 16 --workload cpu-matmul --framework native-cli
```

A request that asks for a GPU is reported as infeasible in this milestone:

```bash
./build/dev/avant plan --cpu-cores 4 --ram-gb 16 --workload cpu-matmul --framework native-cli --gpu-count 1 --vram-gb 24
```

Execute a real CPU workload and report measured results:

```bash
./build/dev/avant run --matrix-size 256 --threads 2
./build/dev/avant run --matrix-size 256 --threads 2 --json
./build/dev/avant run --matrix-size 2048 --threads 2 --timeout-ms 30000 --json
```

Plan from a versioned request document:

```bash
./build/dev/avant plan --request tests/fixtures/request-v1.json --json
```

Exit codes: `0` success/feasible, `2` infeasible or resource-limited, `3` execution failed,
`64` usage error, `70` internal error.

## Terminal identity

The CLI uses a monochrome ASCII mark: a triangular A with a triangular negative
space and a crossbar that ends in an arrow. It is printed at the interactive entry
point and after a successful install. JSON, pipes and automated command execution
never receive the mark.

```text
                         /\
                       //  \\
                      //    \\
                     //      \\
                    //        \\
                   //          \\
                  //            \\
                 //              \\
                //                \\
               //                  \\
                ______________________________________>
                -------------------------------------->
            //                        \\
           //                          \\
          //                            \\
         //                              \\
        //                                \\
```

Narrow terminals automatically receive a 9-line compact variant. The reference
artwork is [docs/brand/avant-logo.svg](docs/brand/avant-logo.svg); see
[docs/brand/README.md](docs/brand/README.md) for the monochrome policy.

## What the current code does

- Discovers logical CPUs, affinity, cgroup v1/v2 CPU quotas and effective memory limits on Linux,
  with native macOS and Windows branches. Host capacity and effective process capacity are
  separate fields.
- Represents fractional CPU quotas accurately (for example `50000/100000` is `0.5` cores).
- Produces versioned `avant.capabilities/v1` and `avant.fabric/v1` JSON reports with provenance.
- Applies `avant.hardware/v1` definitions to create bounded logical CPU/host-memory slices and
  explicitly simulated accelerator/device-memory pools; simulated pools stay unavailable.
- Reports an artificial device model (`avant.device/v1`) with explicit lifecycle, provenance,
  resource mappings, operations, memory domains and backend availability.
- Registers AI operations (`matmul` executable on CPU; element-wise, reduction and attention
  proposed) and validates the requested operation during planning.
- Defines versioned hardware profiles (`avant.profile/v1`) and a builder (`avant.build/v1`)
  that rejects configurations the measured backends cannot support.
- Plans against effective CPU and memory capacity, using a workload/framework registry rather
  than scattered string checks.
- Accepts versioned `avant.request/v1` request documents through `avant plan --request`.
- Executes a deterministic, threaded CPU matrix multiplication with cooperative cancellation,
  a real timeout, a process-local reservation, host-memory accounting and a checksum.
- Reports lifecycle state, termination reason, reservation scope and memory peak in
  `avant.execution/v1`.
- Installs through npm platform packages or a checksum-verified GitHub release archive,
  with manifest-backed verification and uninstall for the shell installer.
- Rejects unsupported workloads, frameworks, GPU/VRAM and unimplemented memory domains.
- Does **not** allocate device memory, claim pinned/unified memory, run distributed work, or
  claim CUDA/PyTorch compatibility.

## Repository map

```
AvanT-framework/
├── include/avant/          Public headers
│   ├── core/               Status, Result, time, shared JSON
│   ├── hardware/           Host/effective CPU, memory and cgroup discovery
│   ├── memory/             Host-memory engine and accounting
│   ├── runtime/            Execution lifecycle, cancellation, reservations
│   ├── scheduler/          Registry, operations, planning and request documents
│   ├── fabric/             Measured logical fabric
│   └── device/             Artificial devices, profiles and builder
├── src/                    Implementations for the public modules
├── tools/avant/            `avant` command-line entry point
├── install.sh              Release/source installer, no git required
├── tests/                  CTest unit and CLI tests
├── docs/                   Architecture, research, integration and decisions
├── examples/               CLI usage notes
├── cmake/                  Package configuration template
├── CMakeLists.txt
├── CMakePresets.json
├── LICENSE                 Apache License 2.0
└── README.md
```

## Design principles

1. Technical correctness before feature breadth.
2. Explicit resource accounting; no hidden oversubscription.
3. A hard boundary between abstraction and physical capability.
4. Hardware and backend independence where practical.
5. Predictable execution and cancellation behavior.
6. Measured performance, not inferred performance.
7. Modular, testable components with narrow interfaces.
8. Security and isolation are platform responsibilities that AvanT must support, not assume.
9. No fake backends or placeholder APIs presented as working.
10. No dependency on ZipCloud or any single model family.

## Documentation

- [Install](docs/install.md) — bootstrap from npm, a release archive or a source tarball.
- [Distribution](docs/distribution.md) — npm package family, lifecycle, security and platform status.
- [CLI](docs/cli.md) — commands, output, JSON errors, exit codes and completion.
- [Foundation report](docs/foundation-report.md) — scope, feasibility, architecture summary,
  milestone and risks.
- [Hardware discovery](docs/hardware-discovery.md) — host versus effective capacity, cgroups,
  affinity and platform verification.
- [CPU runtime](docs/runtime.md) — lifecycle, cancellation, timeout, reservations and metrics.
- [Memory engine](docs/memory-engine.md) — host allocation, accounting and unavailable domains.
- [Artificial compute fabric](docs/fabric.md) — logical pools, memory domains and capacity rules.
- [Artificial hardware model](docs/artificial-hardware.md) — devices, operations, profiles,
  builder and current limitations.
- [Ecosystem audit](docs/ecosystem-audit-2026-12-05.md) — verified baseline, findings,
  disposition and next acceptance gates.
- [Architecture](docs/architecture.md) — modules, resource model, execution lifecycle.
- [Terminology](docs/terminology.md) — normative definitions and accounting rules.
- [Technology evaluation](docs/technology-evaluation.md) — C++, CUDA, Vulkan, HIP, SYCL,
  LLVM, TVM, IREE and memory approaches.
- [ZipCloud integration](docs/integration-zipcloud.md) — responsibility matrix, boundary,
  workflow, security, performance and roadmap.
- [API contracts](docs/api-contracts.md) — current and proposed versioned contracts.
- [Roadmap](docs/roadmap.md) — incremental milestones and acceptance criteria.
- [Engineering guide](docs/engineering.md) — build, style, testing and review rules.
- [Architecture decisions](docs/decisions/) — ADRs for the choices that constrain the project.
- [Changelog](CHANGELOG.md) — release notes and status changes.

## Relationship to ZipCloud

AvanT and ZipCloud are separate products. AvanT must remain usable on a laptop, a research
cluster, another cloud, or through ZipCloud. ZipCloud may use AvanT as one compute
technology; it must not become a mandatory dependency of AvanT.

The first integration boundary is a versioned local process/agent contract, not a C#/C++ in-process
ABI. ZipCloud has an opt-in `AvanTRunner`/`JobExecutor` path that invokes `avant run --json`, and a
planning handshake that reads `avant fabric --json` and `avant plan --json`.
See [docs/integration-zipcloud.md](docs/integration-zipcloud.md).

## License

Apache License 2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
