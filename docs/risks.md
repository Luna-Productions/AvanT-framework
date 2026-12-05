# Risks, dependencies and open questions

## 1. Risk register

Likelihood and impact are qualitative (low / medium / high) and reflect the
state at 0.1.0, not a forecast.

| # | Risk | Likelihood | Impact | Mitigation | Early warning |
| --- | --- | --- | --- | --- | --- |
| R1 | The project drifts into building a compiler or IR, and execution never ships | High | High | ADR-0004 fixes the artifact-based strategy; Tier 3 requires a new ADR with a measured justification | Roadmap starts mentioning "lowering" or "passes" |
| R2 | A capability is claimed in marketing or a README before it exists | Medium | High | Capability ledger with test-enforced evidence; report restates non-claims | A claim that cannot point to a CTest name |
| R3 | No GPU hardware available for verification, so GPU capabilities stay `partial` indefinitely | High | Medium | Keep discovery honest and marked `partial`; schedule a named hardware run before M3 exits | M3 exit criteria cannot be checked |
| R4 | Cross-vendor memory semantics (managed memory, HMM, page faults) cause late OOM or silent migration costs | High | High | Explicit memory domains; managed memory marked oversubscribable and soft; measure before optimising | Allocation succeeds but first access fails |
| R5 | Isolation is overstated: MPS or time slicing presented as a security boundary | Medium | High | Isolation ladder grounded in vendor documentation; admission rejects unsupported levels | A document calls MPS "isolated" |
| R6 | Artifact/ABI mismatch (cubin for the wrong SM, HIP 7.0 break) surfaces as a driver crash | Medium | Medium | Validate architecture and runtime version before launch; version-gate HIP | Driver error instead of a validation error |
| R7 | Measurement noise or clock-domain mistakes produce misleading benchmark claims | Medium | High | Provenance field, repetition and dispersion, calibration before cross-device comparison | A single-number benchmark in a document |
| R8 | Multi-tenant security expectations exceed what the hardware provides | Medium | High | Threat model required before any "secure multi-tenant" claim; `physical_partition`/`exclusive` only | "Runs untrusted workloads safely" appears anywhere |
| R9 | Upstream churn (CUDA 13.x, ROCm 7.x, Vulkan 1.4) breaks probes | Medium | Low | Probe only stable entry points; report versions; CI has no vendor SDK | A probe reports `degraded` on a known-good host |
| R10 | Build or dependency creep makes AvanT hard to adopt | Medium | Medium | Core has no third-party dependency; ADR required for any new one | A `find_package` appears in the root CMakeLists |
| R11 | Scope creep into orchestration (Slurm/Kubernetes replacement) | Medium | Medium | Scope document names it out of scope; AvanT runs under orchestrators | Roadmap adds node allocation |
| R12 | Contributor capacity is concentrated in one person | High | Medium | Documentation-first foundation, ADRs, explicit milestone criteria | Reviews take longer than implementation |
| R13 | The repository name does not match the product name | High | Low | Recorded as open question Q1; rename keeps GitHub redirects | Two repositories with the same content |

## 2. Dependencies

| Dependency | Type | Status | Effect if unavailable |
| --- | --- | --- | --- |
| C++23 toolchain (GCC 13+/Clang 17+) | Hard | Available | Cannot build |
| CMake 3.28+ and Ninja | Hard | Available | Cannot build with presets |
| NVIDIA GPU + driver | Verification | **Not available in CI** | CUDA capabilities stay `partial` |
| AMD GPU + ROCm 7.x | Verification | **Not available in CI** | HIP capabilities stay `partial` |
| Vulkan loader | Verification | Available on the dev host (1.4.309) | Vulkan stays `partial` |
| Vendor documentation access | Design | Available | Design decisions become assumptions |
| Compiler/artifact strategy decision | Design | Deferred by ADR-0004 | GPU execution cannot start |
| Legal review of vendor runtime distribution | Release | Not started | Cannot ship binaries that link vendor runtimes |
| Hardware for M3 exit criteria | Milestone | **Missing** | M3 cannot be accepted |

## 3. Assumptions that must be validated

| # | Assumption | How to validate | Blocking |
| --- | --- | --- | --- |
| A1 | MIG is available only on specific data-centre SKUs | Check the MIG support matrix for each target GPU | Partition support claims |
| A2 | MPS SM percentage bounds compute interference meaningfully for AI workloads | Interference benchmark at M4 | Any QoS claim |
| A3 | Managed memory oversubscription fails at access, not at allocation | Controlled overcommit test on real hardware | Memory accounting design |
| A4 | `cuDeviceTotalMem_v2` is a reliable capacity figure (versus usable memory) | Compare with `nvidia-smi` and allocation tests | Quota accuracy |
| A5 | Vulkan compute performance is within a usable factor of vendor runtimes | Benchmark at M3 research spike | Whether a Vulkan backend is worth building |
| A6 | A single artifact per backend is enough for the first AI workloads | Try a representative kernel set at M3 | Artifact model |
| A7 | Container CPU/memory views are sufficient for quota planning | Compare cgroup limits with `/proc` values | Container support |

## 4. Open questions

| # | Question | Why it matters | Needed by |
| --- | --- | --- | --- |
| Q1 | Is the canonical repository `AvanT` or `AvanT-framework`? | Two names confuse users and CI badges | Before the first public announcement |
| Q2 | Which workload is the first real target: a Neko AI inference kernel, or a neutral GEMM/attention benchmark? | Drives the profiler and planner design | M3 planning |
| Q3 | Is Windows or macOS support required before 1.0? | Affects host discovery, dynamic loading and CI cost | M2 planning |
| Q4 | Is distributed execution a 1.0 goal or post-1.0? | Changes the scheduler design (node-local versus global) | Before M2 |
| Q5 | Do backends need a stable C ABI for third-party plugins? | ABI stability constrains every public type | Before the second external backend |
| Q6 | Who owns published performance numbers, and what is the review process? | R7 and R2 both hinge on it | Before M4 |
| Q7 | What is the threat model for untrusted kernels? | Determines whether isolation claims can be made | Before any multi-tenant claim |
| Q8 | Should the planner accept a config file (JSON/TOML), and with which parser? | Adding a parser is the first real third-party dependency | M4 |
| Q9 | When does AvanT move to C++26? | Reflection and senders would simplify serialization and scheduling | M4 review |

## 5. Decisions already made to reduce risk

- Discovery uses `dlopen`, so CI needs no vendor SDK (R9, R10).
- Every backend reports `execution` separately from `discovery`, so detection
  is never mistaken for capability (R2).
- Quota validation rejects overcommit, so the central claim is executable (R4).
- The isolation ladder is derived from vendor documentation, not invented (R5).
- Milestone exit criteria are written before the milestone starts (R1, R3).
