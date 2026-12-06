"""Run a native AvanT workload from Python.

Install the wheel first:

    python -m build --wheel
    python -m pip install dist/*.whl
    python python/examples/quickstart.py
"""

from __future__ import annotations

from pathlib import Path

import avant


ROOT = Path(__file__).resolve().parents[2]


def main() -> None:
    fabric = avant.Fabric.discover()
    print("fabric:", fabric)
    print("host memory pools:", [pool.id for pool in fabric.memory_pools if pool.available])

    architecture = avant.Architecture.load(
        str(ROOT / "tests" / "fixtures" / "heterogeneous-architecture.json")
    )
    compiled = architecture.compile()
    print("compiled:", compiled)
    print("units:", [(unit.id, unit.backend) for unit in compiled.processing_units])

    runtime = avant.Runtime(compiled)
    workload = avant.Workload.load(
        str(ROOT / "tests" / "fixtures" / "workload-attention.json")
    )
    report = runtime.execute(workload, threads=2)
    print("execution:", report)
    print("scheduler:", report.scheduler, "max_active_nodes:", report.max_active_nodes)
    for output in report.outputs:
        print(output.id, output.values)

    memory = avant.MemoryEngine.from_fabric(fabric)
    left = avant.Tensor.from_values([2, 2], "f64", [1, 2, 3, 4], memory)
    right = avant.Tensor.from_values([2, 2], "f64", [5, 6, 7, 8], memory)
    result = avant.execute_operation("matmul", [left, right], memory, threads=2)
    print("matmul:", result.output.values())


if __name__ == "__main__":
    main()
