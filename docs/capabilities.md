# Capability ledger

Every public claim AvanT makes is listed here and in
`core/src/capability.cpp`. A test (`capability.docs_in_sync`) fails if this
document and the code diverge, so a claim cannot be added to the README or the
report without appearing in this table.

Maturity values:

| Value | Meaning |
| --- | --- |
| `implemented` | Works, and a named test or measurement reproduces it. |
| `partial` | Works for part of the stated scope; the missing part is named in the evidence column. |
| `proposed` | Designed, not built. No code path executes it. |
| `research` | Requires an investigation or a decision before design can start. |
| `not_feasible` | Not achievable under the stated assumptions, or permanently out of scope. |

## Ledger

| Capability id | Maturity | Evidence | Summary |
| --- | --- | --- | --- |
| `core.capability_ledger` | implemented | `test:capability.ledger_invariants` | Machine-readable capability ledger with enforced evidence |
| `core.error_model` | implemented | `test:error.result_and_format` | Result/Status error values without exceptions on the hot path |
| `core.report_json` | implemented | `test:report.json_escaping` | Deterministic JSON report with schema version and escaping |
| `core.session_lifecycle` | implemented | `test:session.lifecycle` | Session state machine: created → probing → ready → closed |
| `host.cpu.topology` | implemented | `test:host.topology_linux` | Logical/physical cores, NUMA nodes, model and selected ISA flags on Linux |
| `host.cpu.topology_fallback` | partial | `test:host.partial_requires_notes` | Logical core count only when /proc or /sys is unavailable |
| `host.memory.inventory` | implemented | `test:host.memory_linux` | Total/available RAM, page size and 2 MiB huge page count on Linux |
| `backend.cuda.discovery` | partial | `test:backends.cuda_absent_reports_unavailable` | CUDA driver API enumeration through dlopen; success path needs CUDA hardware that CI does not have |
| `backend.hip.discovery` | partial | `test:backends.hip_absent_reports_unavailable` | HIP runtime enumeration through dlopen; success path needs ROCm hardware that CI does not have |
| `backend.vulkan.loader_presence` | partial | `test:backends.vulkan_presence_only` | Vulkan loader detection and loader API version; physical device enumeration not implemented |
| `backend.sycl` | research | no probe: requires a compiler toolchain decision | SYCL is a compile-time programming model; there is no runtime object to probe |
| `compute.logical_device_quota` | implemented | `test:device_catalog.rejects_overcommit` | Logical devices validated against physical capacity and isolation |
| `compute.cpu.execution` | proposed | milestone M1b | CPU execution backend with explicit resource accounting |
| `compute.gpu.execution` | proposed | milestone M3 | GPU kernel execution through vendor runtimes |
| `memory.pooling` | proposed | milestone M2 | Size-class pools with per-device accounting and hard limits |
| `memory.transfer` | proposed | milestone M3 | Host/device transfers with explicit direction and completion tracking |
| `scheduler.placement` | proposed | milestone M2 | Resource-fit placement with isolation-aware admission |
| `profiler.measurement` | proposed | milestone M4 | Measured timings and counters labelled with the device they came from |
| `profiler.recommendation` | research | no validated model yet | Bottleneck classification and configuration suggestions |
| `builder.declarative_config` | proposed | milestone M4 | Declarative compute configuration with validation before allocation |
| `capacity.synthetic_physical` | not_feasible | not a software capability; out of scope permanently | Creating physical CPUs, GPUs, RAM or VRAM in software |

## Rules for adding a capability

1. A capability is a claim about behaviour, not about intent. "Supports CUDA"
   is too vague; "enumerates CUDA devices through the driver API and reports
   the result of `cuInit`" is a claim that can be tested.
2. `implemented` requires a reproducible check. If the check needs hardware
   that CI lacks, the capability is `partial` until a recorded run on that
   hardware exists.
3. The evidence column names the CTest case (`test:<name>`) or the milestone
   that will produce the evidence. Never leave it empty for `implemented` or
   `partial`.
4. Removing a capability from the ledger is a breaking change for report
   consumers; mark it `not_feasible` or deprecate it in a release note instead.
