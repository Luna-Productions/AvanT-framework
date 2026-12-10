# Artificial hardware model

**Status:** CPU-backed artificial devices, host-backed software GPUs, profiles
and construction are implemented. Physical GPUs, device memory and storage
backing are unavailable.

## 1. What an artificial device is

An artificial device is a software-defined computational resource backed by
measured physical capacity. It is not a new CPU, GPU, RAM or VRAM device.

| Type | Meaning | Must not imply |
| --- | --- | --- |
| `PhysicalDevice` | A real device reported by an OS or driver probe | Full availability to a workload |
| `LogicalDevice` | A schedulable view over physical capacity | Additional physical capacity |
| `SimulatedDevice` | A planning or testing model | Real hardware performance |
| `ArtificialDevice` | A software-defined device backed by measured capacity | Additional physical capacity |
| `HardwareProfile` | A desired configuration for a workload category | That unavailable hardware exists |
| `BuildResult` | A validated device or profile configuration | A reservation or execution |
| `ArchitectureSpec` | A composition of units, memory, interconnects and queues | An operational device |
| `CompiledDevice` | A validated composition with backend mapping | That execution succeeded |
| `MachineSpec` | An `avant.ahr/v1` AHNR machine | Physical hardware |
| `MachineBuildResult` | A validated AHNR machine and its capacity report | That execution succeeded |

## 2. Device report

`discover_devices()` builds `avant.device/v1` from the measured fabric. The
built-in CPU device is executable; the GPU device is present and explicitly
unavailable with zero capacity. Artificial pools from `avant.hardware/v1` become
logical or simulated devices with their provenance preserved.

Key fields:

| Field | Meaning |
| --- | --- |
| `provenance` | `measured`, `declared`, `software` or `simulated` |
| `executable` | Whether an implemented backend can execute it |
| `software_emulation` | True for CPU-backed software GPUs |
| `mappings` | Which measured resource backs each unit |
| `limits` | Process-local resource limits |
| `limitations` | Explicit unsupported capabilities |

## 3. Profiles and builder

Profiles describe desired configurations, not physical capacity. The builder
rejects:

- unavailable GPU or VRAM requests;
- unknown operations or dtypes;
- requests above measured CPU or memory capacity;
- profiles that require an accelerator without a real accelerator backend.

`avant.profile/v1` and `avant.build/v1` remain supported JSON contracts.

## 4. AHNR machine contract

The `avant.ahr/v1` machine contract is the current high-level artificial-hardware
model. It adds explicit capacity accounting, overcommit policy, software GPU
VRAM, storage profiles and a machine-level validation report.

Use [ahr-engine.md](ahr-engine.md) for the document format. Use
[construction-engine.md](construction-engine.md) for the lower-level
`avant.architecture/v1` composition contract.

## 5. Construction

The construction engine parses `avant.architecture/v1`, validates processing
units, memory spaces, interconnects and queues, and compiles a
`avant.compiled/v1` device. It rejects unsupported units, operations, dtypes,
backends, memory domains and interconnects.

A compiled device with `state=configured` is not operational. Only a successful
execution makes it available.

## 6. Operations

The operation catalog is the authoritative list. It includes matrix,
element-wise, activation, reduction, transform, normalization, softmax and
attention operations implemented as CPU kernels. An operation is not available
on a backend until that backend implements it.

## 7. Non-claims

AvanT does not currently:

- create physical CPUs, GPUs, RAM or VRAM;
- execute attention, training or fine-tuning kernels on accelerators;
- provide a physical GPU, CUDA, HIP, Vulkan or SYCL backend;
- provide device-memory, pinned-memory or peer-memory allocators;
- aggregate multiple machines into one measured device;
- generate kernels or compile model graphs;
- claim that a software GPU is accelerator hardware.

## 8. Verification

The unit suite covers discovery, profiles, builder rejection, construction,
execution, memory limits, registration, timeout cleanup, software-GPU
provenance, AHNR validation and C ABI ownership. See
[tests/test_main.cpp](../tests/test_main.cpp).
