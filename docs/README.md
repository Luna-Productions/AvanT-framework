# AvanT documentation

This directory contains the normative contracts, architecture notes and research
records for AvanT. Start with the document that matches your task.

## Getting started

| Document | Purpose |
| --- | --- |
| [Install](install.md) | Install from npm, a release archive or source |
| [Distribution](distribution.md) | Package family, platform matrix and trust model |
| [CLI](cli.md) | Commands, JSON output, exit codes and completion |
| [Python API](python.md) | Official pybind11 bindings, installation and lifecycle |
| [Examples](../examples/README.md) | Copy-paste command examples |
| [Benchmarks](../benchmarks/README.md) | Reproducible CPU measurement harness |

## Runtime and compute

| Document | Purpose |
| --- | --- |
| [Compute engine](compute-engine.md) | Tensors, operation catalog, workload graphs and reports |
| [Construction engine](construction-engine.md) | Architecture compilation and constructed execution |
| [CPU runtime](runtime.md) | Lifecycle, cancellation, timeout and metrics |
| [Memory engine](memory-engine.md) | Host allocation, alignment and accounting |
| [Fabric](fabric.md) | Logical pools, memory domains and capacity rules |

## Artificial hardware and evolution

| Document | Purpose |
| --- | --- |
| [Artificial hardware model](artificial-hardware.md) | Devices, operations, profiles and builder |
| [Evolution engine](evolution-engine.md) | Experimental candidate search and recommendations |
| [Hardware discovery](hardware-discovery.md) | Host versus effective capacity and cgroups |

## Contracts and architecture

| Document | Purpose |
| --- | --- |
| [API contracts](api-contracts.md) | Versioned JSON contracts |
| [Compatibility](compatibility.md) | Public API, schema, lifetime and thread-safety policy |
| [1.0 readiness](readiness-1.0.md) | Release gates and progression toward 1.0 |
| [Architecture](architecture.md) | Modules, resource model and lifecycle |
| [Terminology](terminology.md) | Normative definitions and accounting rules |
| [Foundation report](foundation-report.md) | Scope, feasibility and risks |
| [Engineering guide](engineering.md) | Build, style, testing and review rules |
| [Technology evaluation](technology-evaluation.md) | Backend and language evaluation |
| [Decisions](decisions/) | Architecture decision records |

## Mission and scope

| Document | Purpose |
| --- | --- |
| [Artificial-hardware focus](decisions/0006-artificial-hardware-focus.md) | Mission, scope and external-platform boundary |
| [Artificial computing architecture](artificial-computing-architecture.md) | Research direction and design constraints |
| [Roadmap](roadmap.md) | Milestones and acceptance criteria |

## Historical and on hold

| Document | Purpose |
| --- | --- |
| [ZipCloud integration](integration-zipcloud.md) | Historical responsibility matrix; on hold |
| [Ecosystem audit](ecosystem-audit-2026-12-05.md) | Historical baseline findings |
| [Process boundary ADR](decisions/0002-process-boundary.md) | Historical external-process decision; on hold |

## Brand

| Document | Purpose |
| --- | --- |
| [Brand](brand/README.md) | Logo artwork and monochrome policy |

## Status vocabulary

- **Implemented**: code exists and is exercised by tests in this repository.
- **Implemented, CI-verified**: code exists and platform CI exercises it.
- **Experimental**: code exists, is tested, and its API or results may change.
- **Unavailable**: the capability is reported but cannot execute in this build.
- **Proposed**: a contract or design sketch exists; no implementation is claimed.
- **Research required**: the problem is not yet solved by this project.
