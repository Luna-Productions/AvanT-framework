<div align="center">

# AvanT

[![CI](https://github.com/g3stavo73/AvanT-framework/actions/workflows/ci.yml/badge.svg)](https://github.com/g3stavo73/AvanT-framework/actions/workflows/ci.yml)

**AvanT Compute Framework**

An independent C++ framework for discovering, configuring, allocating and coordinating
compute resources for AI workloads.

Maintained by **Neko AI**.

</div>

> **Capacity boundary:** AvanT does not create CPUs, GPUs, RAM or VRAM through software.
> It measures and models resources that exist, then allocates, schedules and executes on
> them. A logical device is not additional physical capacity. Host RAM is never reported
> as VRAM. Simulated results are never reported as measured hardware performance.

## Status

This repository is at the **0.1.0 foundation** milestone. It contains a small, tested
capability-discovery and feasibility core, not a complete compute runtime.

| Area | Status | Current evidence |
| --- | --- | --- |
| C++20 build, CMake presets, install rules | **Verified and implemented** | `CMakeLists.txt`, `CMakePresets.json` |
| Core status/result/time primitives | **Verified and implemented** | `include/avant/core/`, tests |
| Linux host CPU and host RAM discovery | **Verified and implemented** | `src/hardware/cpu.cpp`, tests |
| Versioned capability report (JSON) | **Verified and implemented** | `avant doctor --json`, tests |
| CPU/RAM feasibility planning | **Verified and implemented** | `avant plan`, tests |
| GPU discovery and GPU execution | **Proposed** | Not present in this build |
| Memory engine, runtime, scheduler reservations | **Proposed** | Interfaces only in documentation |
| Profiler and compute builder | **Proposed** | Not present in this build |
| C ABI and local daemon | **Proposed** | Contract sketch in `docs/api-contracts.md` |
| Distributed execution | **Research required** | No implementation |
| Creating physical compute capacity | **Not feasible under the project assumptions** | Explicitly out of scope |

The capability report names the GPU backend as unavailable. A GPU request is rejected
with an explanation rather than being silently accepted.

## Quick start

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

Evaluate a CPU/RAM request against the current host:

```bash
./build/dev/avant plan --cpu-cores 4 --ram-gb 16
```

A request that asks for a GPU is reported as infeasible in this milestone:

```bash
./build/dev/avant plan --cpu-cores 4 --ram-gb 16 --gpu-count 1 --vram-gb 24
```

Exit codes: `0` success/feasible, `2` infeasible plan, `64` usage error, `70` internal error.

## What the current code does

- Discovers online logical CPU cores and host memory from Linux `/proc/meminfo`, with a
  `sysinfo` fallback.
- Produces a versioned `avant.capabilities/v1` JSON report.
- Evaluates CPU cores and host RAM against a snapshot of measured availability.
- Rejects GPU/VRAM requests because no GPU backend is compiled.
- Does **not** launch workloads, reserve resources, allocate device memory, profile models,
  or integrate with ZipCloud yet.

## Repository map

```
AvanT-framework/
├── include/avant/          Public headers
│   ├── core/               Status, Result, time
│   ├── hardware/           Host CPU and capability discovery
│   └── scheduler/          Feasibility planning
├── src/                    Implementations for the public modules
├── tools/avant/            `avant` command-line entry point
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

- [Foundation report](docs/foundation-report.md) — scope, feasibility, architecture summary,
  milestone and risks.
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

The proposed first integration boundary is a versioned local process/agent contract, not a
C#/C++ in-process ABI. See [docs/integration-zipcloud.md](docs/integration-zipcloud.md).

## License

Apache License 2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
