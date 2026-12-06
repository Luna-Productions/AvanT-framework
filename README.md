<div align="center">

# AvanT

[![CI](https://github.com/Luna-Productions/AvanT-framework/actions/workflows/ci.yml/badge.svg)](https://github.com/Luna-Productions/AvanT-framework/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)
[![C++](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](CMakeLists.txt)
[![Python](https://img.shields.io/badge/python-3.9%2B-3776AB.svg)](pyproject.toml)
[![Version](https://img.shields.io/badge/version-0.3.0-informational.svg)](CHANGELOG.md)

**An artificial computational architecture construction framework for AI workloads.**

AvanT constructs, composes, compiles, executes, measures, validates and evolves
artificial computational architectures. It discovers the CPU and memory capacity
that actually exists, composes software-defined CPUs, GPUs, processing units,
memory spaces, queues and interconnects over that capacity, and executes
workloads through measured backends where a backend exists. It is a
research-grade C++20 framework, not a GPU driver, cloud provider, IaaS platform,
virtual-machine rental service, hosting platform or cloud control plane.

Maintained by **Neko AI**.

<img src="docs/brand/avant-logo.svg" alt="AvanT logo" width="112" height="112" />

</div>

---

## Mission

AvanT is built to make artificial computational hardware a first-class engineering object.
Its central work is the construction, execution, measurement, validation and evolution of
artificial CPUs, GPUs, RAM, VRAM, specialized memory, tensor/matrix/vector/parallel units,
custom processing units, heterogeneous architectures and artificial interconnects.

AvanT is not intended to become a cloud provider, IaaS platform, virtual-machine rental
service, hosting platform or cloud control plane. It remains independently usable and does
not require ZipCloud or any external platform to construct and execute architectures.

## Why AvanT

AI infrastructure tools often hide the boundary between measured hardware and
logical composition. AvanT keeps that boundary explicit:

- **Measured capacity first.** Host CPU, affinity, cgroup quotas and memory are
  discovered before any device is constructed.
- **Software-defined devices.** Processing units, memory spaces, queues and
  interconnects are composed from a versioned `avant.architecture/v1` document.
- **Real execution evidence.** Workloads run on CPU tensor kernels and report
  wall time, CPU time, checksums and memory peaks. Nothing is inferred.
- **Honest acceleration claims.** A software GPU is reported as
  `software_emulation: true`. Host RAM is never reported as VRAM.
- **Versioned JSON contracts.** Every report and workload document has a schema
  that can be validated by tools and CI.

## What it is, and what it is not

| AvanT is | AvanT is not |
| --- | --- |
| A C++20 framework for measured CPU discovery and logical device composition | A physical GPU, CUDA, HIP, Vulkan or SYCL backend |
| A tensor and operation graph executor over real host memory | A distributed multi-node runtime |
| A construction compiler for processing-unit and memory-space graphs | A cloud provider, IaaS platform, virtual-machine rental service or hosting platform |
| A construction, execution and evolution framework for artificial hardware | A cloud control plane or mandatory external platform |
| A deterministic CPU reference runtime with cancellation and timeouts | A PyTorch or TensorFlow compatibility layer |
| A source of versioned, inspectable JSON evidence | A benchmark that guarantees portable performance |

> **Capacity boundary:** AvanT does not create CPUs, GPUs, RAM or VRAM through
> software. It measures what exists, models what can be composed, and reports
> exactly which parts execute on the host CPU. Simulated or unavailable capacity
> is never presented as measured hardware.

## Current status

The repository is at the **0.3.0 artificial-hardware construction** milestone.
This release adds a tensor compute engine, workload graph execution, and
heterogeneous CPU composition.

| Area | Status | Evidence |
| --- | --- | --- |
| C++20 build, CMake presets, install rules | **Implemented** | `CMakeLists.txt`, `CMakePresets.json` |
| Linux CPU/RAM, affinity and cgroup discovery | **Implemented** | `avant doctor --json` |
| macOS and Windows discovery branches | **Implemented, CI-verified** | Platform CI jobs |
| Versioned capability, fabric and device reports | **Implemented** | `avant doctor`, `avant fabric`, `avant hardware` |
| Operation registry and workload planning | **Implemented** | `avant plan`, `avant.request/v1` |
| Host-memory engine with alignment and accounting | **Implemented** | `HostMemoryEngine`, unit tests |
| CPU matrix runtime with timeout and cancellation | **Implemented** | `avant run`, `avant.execution/v1` |
| Artificial hardware construction engine | **Implemented for CPU-backed devices** | `avant.architecture/v1`, `avant.compiled/v1` |
| Tensor compute engine (`avant::compute`) | **Implemented** | `avant.workload/v1`, `avant.workload-execution/v1` |
| Official Python bindings (`import avant`) | **Implemented on Linux x86_64** | compiled pybind11 extension, `python/tests` |
| Dependency-ready graph scheduling | **Implemented** | independent nodes share the `threads` budget; `scheduler`, `max_active_nodes` |
| Matrix, element-wise, activation, reduction, transform and attention kernels | **Implemented on CPU** | `hardware operations`, unit tests |
| Heterogeneous CPU processing-unit composition | **Implemented** | `matrix`, `tensor`, `vector`, `reduction`, `transform`, `specialized`, `general` unit kinds |
| Host-backed tensor and shared memory spaces | **Implemented** | `tensor_memory`, `shared_memory`, `unified_memory` domains |
| Per-node unit and memory-space placement | **Implemented** | workload-node `unit` / `memory_space`, measured cross-space copies |
| Measured host-memory transfer over compiled interconnects | **Implemented** | `avant hardware transfer`, `avant.transfer/v1` |
| Software GPU | **CPU-backed software execution** | `software_emulation: true` |
| Architectural Evolution Engine | **Experimental** | `avant evolve`, bounded mutation search, recommendation only |
| Physical GPU discovery and execution | **Unavailable** | `gpu:0` reports zero capacity |
| Device memory, pinned memory and peer memory | **Unavailable by design** | Reported with zero capacity |
| Distributed artificial capacity | **Research required** | No multi-node transport or scheduler |
| C ABI and local daemon | **Proposed** | `docs/api-contracts.md` |
| 1.0 readiness | **Not yet; gates documented** | [docs/readiness-1.0.md](docs/readiness-1.0.md) |

### Maturation toward 1.0

The repository does not claim `1.0.0`. The current line is `0.3.0`, and the
remaining work is tracked as explicit gates rather than hidden in roadmap prose:

- [Compatibility and stability policy](docs/compatibility.md) — public API,
  schema versioning, lifetimes, thread safety and resource limits.
- [1.0 readiness assessment](docs/readiness-1.0.md) — what passes, what blocks
  the release and the progression from `0.3.x` to `1.0.0`.
- [Reproducible benchmarks](benchmarks/README.md) — host identity, raw JSON,
  sample counts and median wall time, without portable-performance claims.

The short version: the CPU reference fabric is coherent and tested. Stable
interfaces, fuzzing, concurrency stress tests, signed distribution artifacts and
a reproducible performance study are still open. Physical GPUs remain additive
post-`1.0` backends, not a reason to hide the CPU path.

## Quick start

Requirements: a C++20 compiler, CMake 3.20 or newer, and optionally Ninja.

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

Inspect the measured fabric, artificial devices and available kernels:

```bash
./build/dev/avant fabric
./build/dev/avant hardware
./build/dev/avant hardware operations
./build/dev/avant hardware components
./build/dev/avant hardware profiles --json
```

Construct and execute a CPU architecture:

```bash
./build/dev/avant hardware construct --spec tests/fixtures/architecture-cpu-v1.json
./build/dev/avant hardware execute \
  --spec tests/fixtures/architecture-cpu-v1.json \
  --matrix-size 32 --threads 2 --json
```

Execute a heterogeneous tensor workload:

```bash
./build/dev/avant hardware execute \
  --spec tests/fixtures/heterogeneous-architecture.json \
  --workload tests/fixtures/workload-attention.json \
  --memory-space tensor:0 --threads 2 --json
```

Measure a verified host-memory transfer over a compiled interconnect:

```bash
./build/dev/avant hardware transfer \
  --spec tests/fixtures/architecture-memory-transfer.json \
  --from host:0 --to host:1 --bytes 4096 --json
```

Compare architectures with real local measurements:

```bash
./build/dev/avant evolve --workload attention --operation attention --dtype f64 --matrix-size 64
./build/dev/avant evolve --workload attention --operation attention --dtype f64 --matrix-size 64 --json
./build/dev/avant evolve --matrix-size 64 --max-candidates 6 \
  --thread-options 1,2,4 --unit-options 1,2 --queue-depths 1,4 --json
```

Run the reproducible benchmark harness after a release build:

```bash
./benchmarks/run.sh
```

## Python API

The official Python package is a compiled pybind11 extension, not a subprocess
wrapper or a documentation-only facade. `import avant` calls the same native
discovery, compiler, allocator, kernels and reports as the C++ API.

```bash
python -m pip install build
python -m build --wheel
python -m pip install dist/*.whl
python -m pytest python/tests -q
```

```python
import avant

fabric = avant.Fabric.discover()
architecture = avant.Architecture.load(
    "tests/fixtures/heterogeneous-architecture.json"
)
runtime = avant.Runtime(architecture)
workload = avant.Workload.load("tests/fixtures/workload-attention.json")
report = runtime.execute(workload, threads=2)

print(report.succeeded)
print(report.scheduler, report.max_active_nodes)
print(report.outputs[0].id, report.outputs[0].values)
```

Tensors require an explicit `MemoryEngine`; allocation is never hidden:

```python
memory = avant.MemoryEngine.from_fabric(fabric)
left = avant.Tensor.from_values([2, 2], "f64", [1, 2, 3, 4], memory)
right = avant.Tensor.from_values([2, 2], "f64", [5, 6, 7, 8], memory)
result = avant.execute_operation("matmul", [left, right], memory, threads=2)
print(result.output.values())
```

Native workloads release the GIL during execution. Exceptions map to
`avant.AvantError` subclasses such as `InvalidArgumentError`, `NotFoundError`,
`UnavailableError` and `ResourceExhaustedError`. See
[docs/python.md](docs/python.md) for the complete API and build notes.

The Python wheel is currently built and tested on Linux x86_64 against CPython
3.12 and 3.13. Source builds use the same CMake project as the native
libraries. macOS and Windows Python wheels are not yet part of the release
matrix, so do not assume universal wheel availability.

The evolution engine is experimental. It constructs and measures candidates, then
reports a **recommendation**. It never applies an architecture without explicit
user approval.

Evaluate a resource request:

```bash
./build/dev/avant plan --cpu-cores 4 --ram-gb 16 --workload cpu-tensor --framework native-cli
```

Exit codes: `0` success/feasible, `2` infeasible or resource-limited,
`3` execution failed, `64` usage error, `70` internal error.

## Compute engine

The `avant::compute` module provides:

- Typed host-backed tensors (`f32`, `f64`, `i64`, `u64`) with explicit
  allocators. The compute layer never invents memory capacity.
- A deterministic operation catalog with CPU kernels for 20 operations:
  `matmul`, `add`, `subtract`, `multiply`, `divide`, `relu`, `sigmoid`, `tanh`,
  `gelu`, `scale`, `vector_add`, `vector_scale`, `reduce_sum`, `reduce_mean`,
  `reduce_max`, `transpose`, `reshape`, `softmax`, `layer_norm` and `attention`.
  Every advertised dtype combination is exercised by the test suite.
- `avant.workload/v1` JSON documents with named inputs, a node graph and
  named outputs.
- Dependency-ready execution with per-node unit selection, cancellation,
  timeout, memory accounting and deterministic checksums. Independent nodes run
  concurrently inside the requested worker budget; dependency chains stay
  ordered.
- `avant.workload-execution/v1` reports with scheduler evidence, per-node
  worker count, unit, backend, dtype, shape, wall time, checksum and retained
  output values.

Example workload:

```json
{
  "schema": "avant.workload/v1",
  "id": "attention-smoke",
  "inputs": [
    {"id": "q", "shape": [2, 2], "dtype": "f64", "values": [1, 0, 0, 1]},
    {"id": "k", "shape": [2, 2], "dtype": "f64", "values": [1, 0, 0, 1]},
    {"id": "v", "shape": [2, 2], "dtype": "f64", "values": [10, 20, 30, 40]}
  ],
  "nodes": [
    {"id": "attn", "operation": "attention", "inputs": ["q", "k", "v"],
     "params": {"causal": false}},
    {"id": "norm", "operation": "layer_norm", "inputs": ["attn"]}
  ],
  "outputs": ["norm"]
}
```

See [docs/compute-engine.md](docs/compute-engine.md) for the tensor, operation
and graph contracts.

## Architecture at a glance

```text
hardware discovery
        │
        ▼
avant.fabric/v1 ──► avant.device/v1 ──► avant.architecture/v1
                                             │
                                             ▼
                                    construction compiler
                                             │
                    ┌────────────────────────┼────────────────────────┐
                    ▼                        ▼                        ▼
            processing units          memory spaces              queues
                    │                        │                        │
                    └────────────────────────┴────────────────────────┘
                                             │
                                             ▼
                                    avant.compiled/v1
                                             │
                                             ▼
                               avant::compute workload graph
                                             │
                                             ▼
                              avant.workload-execution/v1
```

Every layer is explicit. A compiled device can be executable or rejected; a
rejected device explains why. Execution never silently falls back to a different
backend.

## Repository map

```text
AvanT-framework/
├── include/avant/
│   ├── core/               Status, Result, time and shared JSON
│   ├── hardware/           Host, affinity, cgroup and capability discovery
│   ├── memory/             Host-memory engine and accounting
│   ├── runtime/            Execution lifecycle, cancellation and reservations
│   ├── scheduler/          Operation/workload registry and planning
│   ├── fabric/             Measured logical fabric
│   ├── device/             Artificial devices, profiles and builder
│   ├── construction/       Architecture compiler and constructed runtime
│   ├── compute/            Tensors, operations and workload graphs
│   └── evolution/          Experimental architecture search
├── src/                    Implementations for the public modules
├── tools/avant/            `avant` command-line entry point
├── python/                 Official pybind11 Python package and pytest suite
├── tests/                  CTest unit, CLI and JSON contract tests
├── docs/                   Architecture, contracts, research and decisions
├── examples/               CLI usage notes
├── packaging/              npm and release packaging
├── install.sh              Release/source installer
├── CMakeLists.txt
└── CMakePresets.json
```

## Design principles

1. **Measure before claiming.** Capacity and performance come from the host, not
   from configuration intent.
2. **Explicit resource accounting.** No hidden oversubscription, no implicit
   memory, no fake VRAM.
3. **Hard abstraction boundaries.** A logical device is not physical hardware.
4. **Deterministic execution.** Fixed inputs, fixed kernels and checksums make
   regressions visible.
5. **Versioned contracts.** JSON schemas are part of the public interface.
6. **Fail closed.** Unsupported operations, dtypes, backends and memory domains
   are rejected with a reason.
7. **No placeholder APIs presented as working.** Proposed features are labelled
   proposed.

## Documentation

- [Organisation documentation](https://luna-productions.github.io/luna-docs/) — company, divisions and the status of every project.
- [Python API](docs/python.md) — installation, native bindings, objects and
  lifecycle rules.
- [Compute engine](docs/compute-engine.md) — tensors, operations, workload graphs
  and execution reports.
- [Construction engine](docs/construction-engine.md) — architecture compilation,
  processing units, memory spaces and constructed execution.
- [CLI](docs/cli.md) — commands, JSON output, errors, exit codes and completion.
- [Foundation report](docs/foundation-report.md) — scope, feasibility and risks.
- [Artificial-hardware focus](docs/decisions/0006-artificial-hardware-focus.md) — mission and
  external-platform scope boundary.
- [Hardware discovery](docs/hardware-discovery.md) — host versus effective
  capacity, cgroups and affinity.
- [CPU runtime](docs/runtime.md) — lifecycle, cancellation, timeout and metrics.
- [Memory engine](docs/memory-engine.md) — host allocation and accounting.
- [Artificial compute fabric](docs/fabric.md) — logical pools and capacity rules.
- [Artificial hardware model](docs/artificial-hardware.md) — devices, operations,
  profiles and builder.
- [Evolution engine](docs/evolution-engine.md) — experimental candidate search.
- [Architecture](docs/architecture.md) — modules, resource model and lifecycle.
- [Terminology](docs/terminology.md) — normative definitions and accounting rules.
- [Roadmap](docs/roadmap.md) — milestones and acceptance criteria.
- [Engineering guide](docs/engineering.md) — build, style, testing and review rules.
- [Changelog](CHANGELOG.md) — release notes and status changes.

## Independence and scope

AvanT runs on a laptop, workstation, research cluster or container without an
external control plane. Its versioned JSON contracts may be consumed by other
tools, but those tools are optional consumers, not dependencies.

ZipCloud development is on hold. Historical integration notes remain available
for reference, but they are not part of AvanT's mission or 1.0 scope. See
[docs/decisions/0006-artificial-hardware-focus.md](docs/decisions/0006-artificial-hardware-focus.md).

## Citation

Citation metadata is in [CITATION.cff](CITATION.cff). Cite the framework and the
version you used when AvanT contributes to published work.

## License

Apache License 2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
