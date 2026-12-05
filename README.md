# AvanT Compute Framework

AvanT is an independent C++ framework for building, validating and running
customized compute configurations for AI workloads on hardware you already
own.

It gives you one place to answer three questions: what compute does this host
actually expose, how is it carved into usable allocations, and where should a
given workload run. The framework is developed by Neko AI and is designed to be
useful outside Neko AI's own projects.

**Status: 0.1.0 foundation.** Host and device discovery work. No execution
backend exists yet. See [docs/capabilities.md](docs/capabilities.md) for the
exact claim list, and [docs/foundation-report.md](docs/foundation-report.md)
for the technical assessment behind this repository.

## What AvanT does not do

AvanT does not create CPUs, GPUs, RAM or VRAM in software. It cannot add
physical capacity, and it never presents a logical device as extra hardware.

- A logical device is a quota plus an isolation guarantee over one physical
  device. The catalog rejects quotas that do not fit.
- RAM is never reported as VRAM, and device memory is never reported as host
  memory.
- Simulated results are labelled simulated. They are never presented as
  hardware measurements.

These boundaries are restated in every machine-readable report so that a
consumer cannot read the inventory as a capacity promise.

## Quick start

Requirements: CMake 3.28+, a C++23 compiler (GCC 13+, Clang 17+), and Ninja.
Linux is the supported platform for 0.1.0; other platforms compile with reduced
discovery and say so in the report.

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
./build/debug/avant_probe
```

Machine-readable output:

```bash
./build/debug/avant_probe --json | python3 -m json.tool
```

Example of a host without an NVIDIA or AMD driver (trimmed):

```text
AvanT 0.1.0 (foundation)
build      gcc 14.2.0, C++202302, Debug, rev ...
generated  2026-12-05T17:33:48Z

HOST
  cpu        AMD EPYC 9B14 (2 physical / 4 logical, 1 NUMA)
  isa        sse4_2 avx avx2 fma f16c avx512f avx512bw avx512_vnni avx512_bf16
  memory     15.6 GiB total / 13.5 GiB available, page 4096 B, 2 MiB huge pages 0
  discovery  implemented

BACKENDS
  host_cpu   available   discovery=implemented  execution=proposed  devices=1
  cuda       unavailable discovery=partial      execution=proposed  devices=0
             no CUDA driver library found: ...
  hip        unavailable discovery=partial      execution=proposed  devices=0
  vulkan     available   discovery=partial      execution=proposed  devices=0
             loader API 1.4.309; physical device enumeration is not implemented in M1
```

## What works today

| Area | State | Detail |
| --- | --- | --- |
| Host inventory | works on Linux | CPU model, physical/logical cores, NUMA nodes, selected ISA flags, RAM, page size, 2 MiB huge pages |
| CUDA discovery | partial | Driver API via `dlopen`; no SDK link, no context creation |
| HIP discovery | partial | Runtime API via `dlopen`; device count, name, memory, runtime version |
| Vulkan discovery | partial | Loader presence and loader API version; devices are not enumerated |
| Logical device quotas | works | Memory and compute quotas validated against physical capacity |
| Session lifecycle | works | `created -> probing -> ready -> closed`, idempotent probe |
| Execution | not implemented | Every backend reports `execution: proposed` |
| Scheduling, profiling, builder | not implemented | Designed in [docs/architecture.md](docs/architecture.md) |

## Repository layout

```text
include/avant/        public headers (core API, not ABI-stable yet)
core/                 version, errors, capability ledger, report serialization
compute/              device model and catalog validation, host probe
backends/             runtime discovery of vendor drivers (dlopen, no SDK link)
runtime/              session lifecycle
tools/avant_probe/    inventory CLI (text and JSON)
examples/             minimal use of the public API
tests/                unit tests plus an end-to-end JSON schema check
docs/                 scope, architecture, terminology, ADRs, roadmap, risks
```

`scheduler/`, `profiler/` and `compute/memory/` are intentionally absent. They
are specified in the architecture and roadmap and will be created when the
first code that belongs there exists; empty directories would suggest progress
that has not happened.

## Documentation

- [Foundation report](docs/foundation-report.md) - scope, feasibility, decisions, risks.
- [Scope and boundaries](docs/scope.md)
- [Architecture](docs/architecture.md)
- [Terminology](docs/terminology.md)
- [Design principles](docs/design-principles.md)
- [Technology evaluation](docs/technology-evaluation.md)
- [Capability ledger](docs/capabilities.md)
- [Roadmap](docs/roadmap.md) and [first milestone](docs/milestone-1.md)
- [Build guide](docs/build.md), [testing strategy](docs/testing-strategy.md),
  [coding conventions](docs/coding-conventions.md)
- [Licensing](docs/licensing.md)
- [Architecture decision records](docs/adr/)

## Building and testing

```bash
cmake --preset debug          # warnings are errors
cmake --build --preset debug
ctest --preset debug
cmake --preset asan && cmake --build --preset asan && ctest --preset asan
```

The build has no third-party dependencies. Tests use a small in-tree harness so
the suite runs offline and on any C++23 toolchain.

## License

Apache-2.0. See [LICENSE](LICENSE) and [docs/licensing.md](docs/licensing.md)
for third-party and driver licensing considerations.

## Maintainer

Neko AI.
