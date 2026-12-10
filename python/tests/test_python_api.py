"""End-to-end tests for the official AvanT Python API."""

from __future__ import annotations

import concurrent.futures
import gc
import json
import threading
import time
from pathlib import Path

import pytest

import avant


ROOT = Path(__file__).resolve().parents[2]
ARCHITECTURE = ROOT / "tests" / "fixtures" / "heterogeneous-architecture.json"
WORKLOAD = ROOT / "tests" / "fixtures" / "workload-attention.json"
HARDWARE = ROOT / "tests" / "fixtures" / "hardware-v1.json"
AHR = ROOT / "tests" / "fixtures" / "ahr-machine-v1.json"
AHR_OVERCOMMIT_REJECT = (
    ROOT / "tests" / "fixtures" / "ahr-machine-overcommit-reject.json"
)


def make_architecture(memory_bytes: int = 8 * 1024 * 1024) -> avant.Architecture:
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
        avant.MemorySpace("python-host", domain="host_ram", bytes=memory_bytes)
    )
    architecture.add_interconnect(
        avant.Interconnect("python-link", "python-pu", "python-host")
    )
    architecture.add_queue(avant.ExecutionQueue("python-queue", depth=2))
    return architecture


@pytest.fixture(scope="module")
def architecture() -> avant.Architecture:
    return avant.Architecture.load(str(ARCHITECTURE))


@pytest.fixture(scope="module")
def runtime(architecture: avant.Architecture) -> avant.Runtime:
    return avant.Runtime(architecture)


@pytest.fixture()
def memory() -> avant.MemoryEngine:
    return avant.MemoryEngine(1024 * 1024)


def test_import_and_version() -> None:
    assert avant.__version__ == avant.version()
    assert len(avant.__version__.split(".")) == 3
    info = avant.version_info()
    assert info["version"] == avant.__version__
    assert info["major"] == int(avant.__version__.split(".")[0])
    assert avant.schemas()["workload"] == "avant.workload/v1"


def test_native_extension_loading() -> None:
    import avant._avant as native

    assert native.__version__ == avant.__version__
    assert native.Fabric is avant.Fabric
    assert native.Tensor is avant.Tensor


def test_fabric_discovery() -> None:
    fabric = avant.Fabric.discover()
    assert fabric.schema == "avant.fabric/v1"
    assert fabric.compute_pools
    assert any(
        pool.available and pool.domain == "host_ram"
        for pool in fabric.memory_pools
    )
    assert fabric.cpu.effective_cores > 0
    payload = json.loads(fabric.to_json())
    assert payload["schema"] == "avant.fabric/v1"
    assert payload["compute_pools"]


def test_fabric_creation() -> None:
    definition = avant.HardwareDefinition.load(str(HARDWARE))
    fabric = avant.Fabric.create(definition)
    ids = {pool.id for pool in fabric.compute_pools}
    assert "cpu-slice-small" in ids
    assert "sim-accelerator" in ids
    simulated = next(
        pool for pool in fabric.compute_pools if pool.id == "sim-accelerator"
    )
    assert simulated.artificial is True
    assert simulated.available is False

    text = HARDWARE.read_text()
    definition = avant.HardwareDefinition.from_json(text)
    assert definition.pools
    from_text = avant.Fabric.create_from_json(text)
    assert {pool.id for pool in from_text.compute_pools} == ids


def test_capabilities_discovery() -> None:
    capabilities = avant.Capabilities.discover()
    assert capabilities.schema == "avant.capabilities/v1"
    assert capabilities.cpu.logical_cores > 0
    assert capabilities.backends
    assert capabilities.cpu.feature_source
    assert capabilities.gpus.source
    document = json.loads(capabilities.to_json())
    assert document["schema"] == "avant.capabilities/v1"
    assert document["gpus"]["schema"] == "avant.hardware-gpu/v1"
    assert document["cpu"]["feature_source"] == capabilities.cpu.feature_source

    gpus = avant.GpuReport.discover()
    assert gpus.schema == "avant.hardware-gpu/v1"
    assert gpus.source == capabilities.gpus.source
    assert len(gpus.physical_gpus) == len(capabilities.gpus.physical_gpus)
    assert "GPU" in " ".join(gpus.limitations)


def test_architecture_round_trip(architecture: avant.Architecture) -> None:
    text = architecture.to_json()
    parsed = avant.Architecture.from_json(text)
    assert parsed.id == architecture.id
    assert parsed.kind == architecture.kind
    assert [unit.id for unit in parsed.processing_units] == [
        unit.id for unit in architecture.processing_units
    ]
    assert [space.id for space in parsed.memory_spaces] == [
        space.id for space in architecture.memory_spaces
    ]
    assert parsed.to_json() == text


def test_architecture_compilation(architecture: avant.Architecture) -> None:
    compiled = architecture.compile()
    assert compiled.executable is True
    assert compiled.state == "configured"
    assert compiled.processing_units
    assert all(unit.backend == "cpu-kernel" for unit in compiled.processing_units)
    assert json.loads(compiled.to_json())["schema"] == "avant.compiled/v1"


def test_programmatic_architecture() -> None:
    architecture = make_architecture()
    compiled = architecture.compile()
    assert compiled.executable is True
    assert compiled.memory_spaces[0].host_backed is True
    assert compiled.memory_spaces[0].available is True


def test_architecture_rejection() -> None:
    report = avant.Architecture("rejected").compile()
    assert report.executable is False
    assert report.state == "unavailable"
    assert report.reasons


def test_workload_execution(
    runtime: avant.Runtime, architecture: avant.Architecture
) -> None:
    workload = avant.Workload.load(str(WORKLOAD))
    report = runtime.execute(workload, threads=2)
    assert report.succeeded is True
    assert report.state == "completed"
    assert report.node_count == 4
    assert report.scheduler in {"sequential", "dependency-ready"}
    assert report.max_active_nodes >= 1
    assert {output.id for output in report.outputs} == {"act", "norm"}
    assert report.outputs[0].values
    payload = json.loads(report.to_json())
    assert payload["schema"] == "avant.workload-execution/v1"
    assert payload["scheduler"] == report.scheduler
    assert all(node["worker_threads"] >= 1 for node in payload["nodes"])
    assert runtime.device.id == architecture.id


def test_workload_json_round_trip(runtime: avant.Runtime) -> None:
    workload = avant.Workload.load(str(WORKLOAD))
    document = workload.to_json()
    parsed = avant.Workload.from_json(document)
    assert parsed.id == workload.id
    assert [node.id for node in parsed.nodes] == [
        node.id for node in workload.nodes
    ]
    report = runtime.execute_json(document, threads=2)
    assert report.succeeded is True
    assert report.workload == workload.id


def test_runtime_from_architecture(architecture: avant.Architecture) -> None:
    runtime = avant.Runtime(architecture)
    report = runtime.execute(avant.Workload.load(str(WORKLOAD)), threads=1)
    assert report.succeeded is True


def test_benchmark_execution(runtime: avant.Runtime) -> None:
    report = runtime.execute_benchmark(
        operation="matmul", dtype="f64", matrix_size=32, threads=2
    )
    assert report.succeeded is True
    assert report.state == "completed"
    assert report.checksum != 0
    assert report.matrix_size == 32


def test_tensor_operations(memory: avant.MemoryEngine) -> None:
    left = avant.Tensor.from_values([2, 2], "f64", [1, 2, 3, 4], memory)
    right = avant.Tensor.from_values([2, 2], "f64", [5, 6, 7, 8], memory)
    assert left.shape == [2, 2]
    assert left.dtype == "f64"
    assert left.bytes == 32
    assert left[0] == 1
    assert left[-1] == 4
    left[0] = 9
    assert left[0] == 9

    added = avant.execute_operation("add", [left, right], memory, threads=2)
    assert added.output.values() == [14, 8, 10, 12]
    multiplied = avant.execute_operation(
        "matmul", [left, right], memory, threads=2
    )
    assert multiplied.output.shape == [2, 2]
    assert multiplied.output.checksum != 0
    assert memory.stats().current_bytes > 0


def test_tensor_lifetime() -> None:
    def build() -> avant.Tensor:
        engine = avant.MemoryEngine(1024 * 1024)
        return avant.Tensor.from_values([2], "f64", [3, 4], engine)

    tensor = build()
    gc.collect()
    assert tensor.valid is True
    assert tensor.values() == [3, 4]


def test_memory_accounting(memory: avant.MemoryEngine) -> None:
    tensor = avant.Tensor.zeros([16], "f64", memory)
    assert memory.stats().current_bytes >= tensor.bytes
    del tensor
    gc.collect()
    assert memory.stats().current_bytes == 0


def test_error_conversion(memory: avant.MemoryEngine) -> None:
    with pytest.raises(avant.InvalidArgumentError):
        avant.Tensor.from_values([1], "not-a-dtype", [1], memory)
    with pytest.raises(avant.NotFoundError):
        avant.Architecture.load(str(ROOT / "does-not-exist.json"))
    tensor = avant.Tensor.zeros([1], "f64", memory)
    with pytest.raises(avant.AvantError):
        avant.execute_operation("not-an-operation", [tensor], memory)


def test_runtime_rejects_non_executable_architecture() -> None:
    with pytest.raises(avant.UnavailableError):
        avant.Runtime(avant.Architecture("rejected"))


def test_concurrent_native_execution(runtime: avant.Runtime) -> None:
    workload = avant.Workload.load(str(WORKLOAD))

    def execute_once() -> tuple[int, ...]:
        report = runtime.execute(workload, threads=1)
        assert report.succeeded is True
        return tuple(output.checksum for output in report.outputs)

    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        checksums = list(pool.map(lambda _: execute_once(), range(4)))
    assert len(set(checksums)) == 1


def test_gil_released_during_native_execution() -> None:
    runtime = avant.Runtime(make_architecture(64 * 1024 * 1024))
    workload = avant.Workload.from_benchmark("matmul", "f64", 768)
    counter = [0]
    stop = threading.Event()

    def tick() -> None:
        while not stop.is_set():
            counter[0] += 1

    thread = threading.Thread(target=tick)
    thread.start()
    try:
        started = time.perf_counter()
        report = runtime.execute(workload, threads=1)
        elapsed = time.perf_counter() - started
    finally:
        stop.set()
        thread.join()
    assert report.succeeded is True
    assert elapsed > 0.01
    assert counter[0] > 0


def test_evolution() -> None:
    request = avant.EvolutionRequest(
        workload="inference",
        operation="matmul",
        dtype="f64",
        matrix_size=32,
        target_threads=1,
        search=avant.EvolutionSearchSpace(
            max_candidates=2,
            include_software_gpu=False,
            include_wide_composition=False,
            include_hierarchical_memory=False,
        ),
    )
    report = avant.evolve(request)
    assert report.schema == "avant.evolution/v1"
    assert report.candidates
    assert report.recommended_candidate
    assert report.requires_user_approval is True
    assert report.selection.applied is False
    assert json.loads(report.to_json())["schema"] == "avant.evolution/v1"


def test_ahr_machine_validation_and_execution() -> None:
    spec = avant.parse_ahr_machine(AHR.read_text())
    assert spec.id == "ahr:cpu-small"
    assert spec.cpu_units
    assert spec.memory_spaces

    validation = avant.validate_ahr_machine(spec)
    assert validation.schema == "avant.ahr-validation/v1"
    assert validation.valid is True
    assert validation.capacity.artificial.vcpus == 8
    assert validation.capacity.backed.worker_threads <= 2
    assert validation.capacity.unavailable.storage_bytes == 1073741824

    build = avant.build_ahr_machine(spec)
    assert build.schema == "avant.ahr-build/v1"
    assert build.accepted is True
    assert build.device.executable is True

    report = avant.execute_ahr_machine(build, matrix_size=16, threads=1)
    assert report.succeeded is True
    assert report.wall_time_us > 0
    assert json.loads(avant.ahr_validation_to_json(validation))["schema"] == (
        "avant.ahr-validation/v1"
    )
    assert json.loads(avant.ahr_capacity_to_json(validation.capacity))["schema"] == (
        "avant.ahr-capacity/v1"
    )
    assert json.loads(avant.ahr_build_to_json(build))["schema"] == (
        "avant.ahr-build/v1"
    )


def test_ahr_programmatic_spec() -> None:
    spec = avant.AhrMachineSpec()
    spec.id = "ahr:python"
    spec.backend = "auto"
    spec.cpu_units = [
        avant.AhrCpuUnit("cpu:0", "matrix", vcpus=2, threads=1)
    ]
    spec.memory_spaces = [
        avant.AhrMemorySpace("ram:0", "host_ram", 4 * 1024 * 1024)
    ]
    validation = avant.validate_ahr_machine(spec)
    assert validation.valid is True
    assert validation.capacity.artificial.memory_bytes == 4 * 1024 * 1024
    assert validation.capacity.backed.memory_bytes == 4 * 1024 * 1024
    assert validation.capacity.unavailable.memory_bytes == 0
    assert "avant.ahr/v1" in avant.ahr_machine_to_json(spec)


def test_ahr_logical_units_scale_without_threads() -> None:
    spec = avant.AhrMachineSpec()
    spec.id = "ahr:python-logical"
    spec.backend = "auto"
    spec.cpu_units = [
        avant.AhrCpuUnit(
            "cpu:0", "matrix", vcpus=2, threads=1, logical_units=1000
        )
    ]
    spec.memory_spaces = [
        avant.AhrMemorySpace("ram:0", "host_ram", 4 * 1024 * 1024)
    ]
    build = avant.build_ahr_machine(spec)
    assert build.accepted is True
    assert build.validation.capacity.artificial.logical_units == 1000
    assert build.validation.capacity.artificial.vcpus == 2000
    assert build.validation.capacity.artificial.requested_worker_threads == 1
    assert build.device.worker_threads == 1
    assert build.device.processing_units[0].logical_units == 1000


def test_ahr_overcommit_requires_policy() -> None:
    spec = avant.parse_ahr_machine(AHR_OVERCOMMIT_REJECT.read_text())
    build = avant.build_ahr_machine(spec)
    assert build.accepted is False
    assert any(
        error.code == "memory.overcommit_rejected"
        for error in build.validation.errors
    )
    assert build.validation.capacity.unavailable.memory_bytes > 0
