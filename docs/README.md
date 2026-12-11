# AvanT documentation

This directory contains the normative contracts, architecture notes and research
records for AvanT. Start with the document that matches your task.

## Getting started

| Document | Purpose |
| --- | --- |
| [Install](install.md) | Build, install and consume the C++ library, C ABI and language bindings |
| [Distribution](distribution.md) | Native archives, Python wheels, language source packages and the platform matrix |
| [Python API](python.md) | Official pybind11 bindings, installation and lifecycle |
| [Language bindings](../bindings/README.md) | TypeScript, Rust and C# wrappers over the C ABI |
| [C ABI](c-abi.md) | Versioned native integration contract for Angius |
| [Examples](../examples/README.md) | C++, C ABI and Python examples |
| [Benchmarks](../benchmarks/README.md) | Reproducible CPU measurement harness |
| [Performance evidence](performance.md) | Published baseline, methodology and target-ratio policy |
| [Android portability](android-portability.md) | arm64-v8a cross-build evidence and unverified Android runtime items |

## AHNR engine

| Document | Purpose |
| --- | --- |
| [Architecture](architecture.md) | Modules, four capacity concepts, lifecycle and boundaries |
| [AHNR engine](ahr-engine.md) | Machine document, validation, overcommit and capacity reports |
| [Artificial hardware model](artificial-hardware.md) | Devices, operations, profiles and construction |
| [Hardware discovery](hardware-discovery.md) | Host versus effective capacity and cgroups |

## Runtime and compute

| Document | Purpose |
| --- | --- |
| [Compute engine](compute-engine.md) | Tensors, operation catalog, workload graphs and reports |
| [Construction engine](construction-engine.md) | Architecture compilation and constructed execution |
| [CPU runtime](runtime.md) | Lifecycle, cancellation, timeout and metrics |
| [Memory engine](memory-engine.md) | Host allocation, alignment and accounting |
| [Fabric](fabric.md) | Logical pools, memory domains and capacity rules |
| [Evolution engine](evolution-engine.md) | Experimental candidate search and recommendations |

## Contracts and architecture

| Document | Purpose |
| --- | --- |
| [API contracts](api-contracts.md) | Versioned JSON contracts |
| [Compatibility](compatibility.md) | Public API, schema, ABI, lifetime and thread-safety policy |
| [1.0 readiness](readiness-1.0.md) | Release gates and progression toward 1.0 |
| [Terminology](terminology.md) | Normative definitions and accounting rules |
| [Foundation report](foundation-report.md) | Scope, feasibility and risks |
| [Engineering guide](engineering.md) | Build, style, testing and review rules |
| [Technology evaluation](technology-evaluation.md) | Backend and language evaluation |
| [Decisions](decisions/) | Architecture decision records |

## Mission and scope

| Document | Purpose |
| --- | --- |
| [AHNR and Angius boundary](decisions/0007-ahrn-engine-and-c-abi.md) | Mission, C ABI and project boundary |
| [Multi-language bindings](decisions/0008-multi-language-bindings.md) | TypeScript, Rust and C# wrappers over the C ABI |
| [Artificial-hardware focus](decisions/0006-artificial-hardware-focus.md) | Mission, scope and external-platform boundary |
| [Artificial computing architecture](artificial-computing-architecture.md) | Research direction and design constraints |
| [Roadmap](roadmap.md) | Milestones and acceptance criteria |

## Historical

| Document | Purpose |
| --- | --- |
| [Ecosystem audit](ecosystem-audit-2026-12-05.md) | Historical baseline findings |
| [Process boundary ADR](decisions/0002-process-boundary.md) | Historical external-process decision; superseded by the C ABI |

## Brand

| Document | Purpose |
| --- | --- |
| [Brand](brand/README.md) | Logo artwork and usage |

## Status vocabulary

- **Implemented**: code exists and is exercised by tests in this repository.
- **Implemented, CI-verified**: code exists and platform CI exercises it.
- **Experimental**: code exists, is tested, and its API or results may change.
- **Unavailable**: the capability is reported but cannot execute in this build.
- **Proposed**: a contract or design sketch exists; no implementation is claimed.
- **Research required**: the problem is not yet solved by this project.
