# Python API

`avant` is the official Python package for AvanT. It is a compiled
[pybind11](https://pybind11.readthedocs.io/) extension over the native C++20
framework. It is not a subprocess wrapper, a REST client or a Python
reimplementation of the framework.

The extension exposes the same objects that the C++ API uses:

- measured fabric and capability discovery;
- `avant.architecture/v1` parsing, serialization and compilation;
- `avant.workload/v1` graph construction, parsing and serialization;
- typed host-backed tensors and the native CPU operation catalog;
- workload execution with scheduler, placement, timing, checksum and memory
  evidence;
- the experimental evolution engine;
- versioned JSON report serialization through `to_json()`.

## Status and platform support

| Area | Status |
| --- | --- |
| CPython 3.12 and 3.13 on Linux x86_64 | Built and tested in CI |
| Source build through `pip install .` | Supported by the same CMake project |
| macOS and Windows wheels | Not part of the release matrix yet |
| PyPI publication | Not claimed |
| Free-threaded CPython | Not tested |
| Python-side custom kernels or callbacks | Not exposed |

Build a wheel locally and test it in a clean environment:

```bash
python -m pip install build
python -m build --wheel
python -m venv /tmp/avant-venv
/tmp/avant-venv/bin/pip install dist/*.whl pytest
/tmp/avant-venv/bin/python -m pytest python/tests -q
```

For development against the source tree:

```bash
python -m pip install -e . --no-build-isolation
```

`--no-build-isolation` requires `pybind11`, `scikit-build-core` and CMake to be
installed in the active environment. The extension is built with
`AVANT_BUILD_PYTHON=ON`, `AVANT_BUILD_TESTS=OFF` and `AVANT_INSTALL_NATIVE=OFF`;
the C++ CMake package and the C ABI shared library are not installed into the
wheel.

## Quick start

```python
import avant

fabric = avant.Fabric.discover()
architecture = avant.Architecture.load(
    "tests/fixtures/heterogeneous-architecture.json"
)
runtime = avant.Runtime(architecture)
workload = avant.Workload.load("tests/fixtures/workload-attention.json")
report = runtime.execute(workload, threads=2)

assert report.succeeded
print(report.scheduler, report.max_active_nodes)
for output in report.outputs:
    print(output.id, output.checksum, output.values)
```

The same flow with a programmatically constructed architecture:

```python
import avant

architecture = avant.Architecture(
    "python-cpu", kind="heterogeneous", backend_id="cpu-kernel"
)
architecture.add_processing_unit(
    avant.ProcessingUnit(
        "python-pu",
        "general",
        operations=["add", "matmul"],
        dtypes=["f64"],
        memory_bytes=4096,
    )
)
architecture.add_memory_space(
    avant.MemorySpace("python-host", domain="host_ram", bytes=8 * 1024 * 1024)
)
architecture.add_interconnect(
    avant.Interconnect("python-link", "python-pu", "python-host")
)
architecture.add_queue(avant.ExecutionQueue("python-queue", depth=2))

runtime = avant.Runtime(architecture)
workload = avant.Workload("sum")
workload.add_input("a", [2, 2], "f64", [1, 2, 3, 4])
workload.add_input("b", [2, 2], "f64", [5, 6, 7, 8])
workload.add_node("sum", "add", ["a", "b"])
workload.add_output("sum")

report = runtime.execute(workload, threads=2)
print(report.outputs[0].values)
```

## Object map

| Python object | Native source | Purpose |
| --- | --- | --- |
| `Fabric` | `avant::FabricReport` | Measured compute and memory pools |
| `Capabilities` | `avant::CapabilityReport` | Host CPU, memory and backend evidence |
| `HardwareDefinition` | `avant::HardwareDefinition` | Artificial pool declarations |
| `Architecture` | `avant::ArchitectureSpec` | Declarative `avant.architecture/v1` document |
| `ProcessingUnit` | `avant::ProcessingUnitSpec` | Unit kind, operations, dtypes and threads |
| `MemorySpace` | `avant::MemorySpaceSpec` | Declared memory domain and capacity |
| `Interconnect` | `avant::InterconnectSpec` | Local link declaration |
| `ExecutionQueue` | `avant::ExecutionQueueSpec` | Queue depth and policy |
| `CompiledDevice` | `avant::CompiledDevice` | Validated compiled architecture |
| `Runtime` | `avant::compile_architecture` + execution | Executes workloads on a compiled device |
| `MemoryEngine` | `avant::HostMemoryEngine` | Explicit tensor allocation budget |
| `Tensor` | `avant::compute::Tensor` | Typed host-backed tensor |
| `OperationParams` | `avant::compute::OperationParams` | Axis, epsilon, scale, causal and shape |
| `Workload` | `avant::compute::ComputeGraph` | `avant.workload/v1` graph |
| `ExecutionReport` | `avant::compute::GraphExecutionReport` | `avant.workload-execution/v1` evidence |
| `BenchmarkReport` | `avant::ExecutionReport` | Legacy compiled-device benchmark evidence |
| `EvolutionRequest` | `avant::EvolutionRequest` | Bounded candidate-search intent |
| `EvolutionReport` | `avant::EvolutionReport` | Candidate measurements and recommendation |
| `AhrMachineSpec` | `avant::ahr::MachineSpec` | `avant.ahr/v1` machine |
| `AhrValidation` | `avant::ahr::ValidationReport` | Validation and four-concept capacity |
| `AhrMachineBuild` | `avant::ahr::MachineBuildResult` | Accepted or rejected machine |
| `RuntimeExecutionReport` | `avant::ExecutionReport` | `avant.execution/v1` evidence |

## Discovery

```python
fabric = avant.Fabric.discover()
print(fabric.os, fabric.architecture)
print([pool.id for pool in fabric.compute_pools])
print([pool.id for pool in fabric.memory_pools])
```

`Fabric.discover()` measures the local host. It never invents capacity. Use
`Fabric.create(definition)` or `Fabric.create_from_json(text)` to add artificial
pools over measured parents.

`Capabilities.discover()` returns the capability report also exposed by the C
ABI `avant_engine_capabilities()` call.
`HardwareDefinition` accepts programmatic `ArtificialPoolSpec` objects or an
`avant.hardware/v1` document.

## AHNR machines

```python
import avant

spec = avant.parse_ahr_machine(document)
validation = avant.validate_ahr_machine(spec)
print(validation.valid, validation.capacity.unavailable.memory_bytes)

build = avant.build_ahr_machine(spec)
if build.accepted:
    report = avant.execute_ahr_machine(
        build, operation="matmul", dtype="uint64",
        matrix_size=32, threads=1, timeout_ms=0,
    )
    print(report.succeeded, report.wall_time_us)
```

`parse_ahr_machine` returns an `AhrMachineSpec`. `validate_ahr_machine` returns
`AhrValidation` with separate `host`, `artificial`, `backed`, `unavailable` and
`execution` sections. `build_ahr_machine` returns `AhrMachineBuild`; a rejected
machine keeps its full validation report. `execute_ahr_machine` refuses a
machine that was not accepted.

## Architecture compilation

`Architecture` validates identifiers and kinds in Python, then delegates
semantic validation to the native compiler:

```python
compiled = architecture.compile()
if not compiled.executable:
    print(compiled.reasons)
```

Compilation returns a `CompiledDevice` even when the architecture is rejected.
`Runtime` refuses to execute a non-executable device and raises
`avant.UnavailableError`.

`Architecture.to_json()` and `CompiledDevice.to_json()` return the same versioned
documents as the C++ and C ABI APIs. `Architecture.from_json()` and `Architecture.load()` parse
them back. Serialized architecture documents round-trip through the native
parser.

## Tensors and operations

Tensors require an explicit memory engine:

```python
memory = avant.MemoryEngine(64 * 1024 * 1024)
left = avant.Tensor.from_values([2, 2], "f64", [1, 2, 3, 4], memory)
right = avant.Tensor.from_values([2, 2], "f64", [5, 6, 7, 8], memory)
result = avant.execute_operation("matmul", [left, right], memory, threads=2)
print(result.output.values())
print(memory.stats().peak_bytes)
```

`MemoryEngine.from_fabric(fabric, pool_id="")` creates an engine bounded by an
available `host_ram` pool. The tensor owns a shared allocation; it remains valid
after the engine object is released, while the allocation budget remains
accounted for in the shared memory state.

`operation_catalog()` and `component_catalog()` return the native operation and
unit-kind catalogs. `Tensor` supports `shape`, `dtype`, `element_count`, `bytes`,
`valid`, `checksum`, `values()`, `get()`, `set()` and Python indexing.

## Workloads and execution

`Workload` supports both object and keyword construction:

```python
workload = avant.Workload("attention")
workload.add_input("q", [2, 2], "f64", [1, 0, 0, 1])
workload.add_input("k", [2, 2], "f64", [1, 0, 0, 1])
workload.add_input("v", [2, 2], "f64", [10, 20, 30, 40])
workload.add_node(
    "attn",
    "attention",
    ["q", "k", "v"],
    avant.OperationParams(causal=False),
)
workload.add_output("attn")
```

`Runtime.execute(workload, threads=0, timeout_ms=0, queue_id="", memory_space="")`
runs the graph through the native construction runtime. A value of `0` for
`threads` uses the compiled device's worker budget. The report exposes:

- `succeeded`, `state`, `termination_reason`;
- `scheduler` and `max_active_nodes`;
- `outputs`, `nodes`, `transfers`, `reasons` and `warnings`;
- `wall_time_us`, `cpu_time_us`, `memory_peak_bytes`;
- per-node `worker_threads`, `unit`, `backend`, `checksum` and `shape`.

`Runtime.execute_json(text, ...)` accepts an `avant.workload/v1` document
directly. `Runtime.execute_benchmark(...)` exposes the legacy deterministic
compiled-device benchmark path.

Heavy native calls release the GIL. `Runtime` is safe to call from multiple
Python threads when the compiled device and workload objects are not mutated
concurrently. The native execution path uses its own bounded worker threads.

## Evolution

```python
request = avant.EvolutionRequest(
    workload="inference",
    operation="matmul",
    dtype="f64",
    matrix_size=64,
    search=avant.EvolutionSearchSpace(max_candidates=4),
)
report = avant.evolve(request)
print(report.recommended_candidate, report.recommendation_speedup)
```

The evolution engine is experimental. It constructs, executes and measures
candidates, then reports a recommendation. It never applies a candidate without
explicit user approval. `report.selection.applied` remains `False` in this
release.

## Exceptions

| Exception | Native status |
| --- | --- |
| `AvantError` | Base class for all native failures |
| `InvalidArgumentError` | `invalid_argument` |
| `UnsupportedError` | `unsupported` |
| `NotFoundError` | `not_found` |
| `ResourceExhaustedError` | `resource_exhausted` |
| `UnavailableError` | `unavailable` |
| `InternalError` | `internal` |

The exception message contains the native status text. Python does not retry,
fall back to another backend or silently change the requested operation.

## JSON contracts

Every report class exposes `to_json()`. The `avant.schemas()` dictionary returns
the contract identifiers implemented by the native library, including
`avant.architecture/v1`, `avant.compiled/v1`, `avant.workload/v1`,
`avant.workload-execution/v1` and `avant.evolution/v1`.

## Testing

The Python suite is in `python/tests`. It covers:

- clean extension loading and version agreement;
- fabric, capability and artificial-pool discovery;
- architecture round-trip and compilation;
- programmatic architecture construction;
- workload execution and report evidence;
- tensor operations, indexing and memory accounting;
- lifetime and exception mapping;
- concurrent execution and GIL release;
- evolution.

Run it against an installed wheel, not the source package, to verify packaging:

```bash
python -m build --wheel
python -m venv /tmp/avant-test
/tmp/avant-test/bin/pip install dist/*.whl pytest
/tmp/avant-test/bin/python -m pytest python/tests -q
```
