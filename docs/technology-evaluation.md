# Technology evaluation

Scope: what AvanT should build on, what it should learn from, and what it
should not adopt. Statements marked **[verified]** were checked against primary
documentation during this evaluation (December 2026) and are listed in the
sources at the end. Statements marked **[assumption]** are plausible but not
verified here; they must not be treated as facts in design documents or
release notes until checked.

No benchmark was run for this report. Every performance statement below is a
qualitative expectation and is labelled as such.

## 1. Language and build baseline

### C++23

**[verified]** C++23 was completed in February 2023. **[verified]** C++26
completed technical work in March 2026 and is in the ISO approval process.

Decision: **C++23 is the baseline.** It provides `std::expected`, `std::span`,
`std::mdspan`, concepts and `std::to_chars` for floating point, which cover
this project's needs without a utility library. C++26's headline features
(static reflection, contracts, senders/receivers) would simplify parts of the
scheduler and serialization, but toolchain and standard-library support is
still uneven across the compilers AvanT must support. Revisit at M4, when the
scheduler and profiler exist and the benefit can be measured.

`std::expected` is used for all fallible APIs (`avant::Result<T>`). Exceptions
are confined to the session boundary, because vendor libraries still throw.

### CMake

**[verified]** CMake 4.x is current; presets, `FetchContent` and
`find_package(... FIND_PACKAGE_ARGS)` are supported.

Decision: **CMake with presets, Ninja generator, zero mandatory third-party
dependencies.** `FetchContent` is allowed only for development tooling that is
not part of the shipped library, and only with pinned commit hashes. A compute
framework that cannot be configured offline is a framework that cannot be
audited.

Alternatives considered:

| Option | Why not (now) |
| --- | --- |
| Bazel | Strong for monorepos, but adds a large toolchain requirement for users who only want the library |
| Meson | Good ergonomics, smaller ecosystem for C++ library consumers |
| Hand-written Makefiles | No dependency graph, no install/export story |

The build is intentionally unexciting. Excitement in a build system is a cost.

## 2. GPU execution technologies

### CUDA

**[verified]** CUDA 13.x is the current line. The driver API exposes device
enumeration (`cuInit`, `cuDeviceGetCount`, `cuDeviceGetName`,
`cuDeviceTotalMem_v2`, `cuDeviceGetAttribute`) without linking a runtime.
**[verified]** Two allocation families exist: the stream-ordered allocator
(`cudaMallocAsync`/`cudaFreeAsync`, memory pools) and virtual memory management
(`cuMemCreate`/`cuMemMap`), and extended GPU memory can be mapped through
either.

Reusable:

- Driver API enumeration for discovery, loaded with `dlopen`. This is what
  AvanT does today: no SDK at build time, no context creation, and a missing
  driver is a normal result.
- VMM for large allocations with explicit physical backing — the right
  primitive for a pool that must report exactly what it reserved.
- Stream-ordered allocation for the fast path inside a pool.

Unsuitable as a core dependency:

- Linking `libcudart` into the core library. It forces a CUDA toolkit at build
  time and drags a runtime into every consumer.
- CUDA-specific types in public headers.

Decision: **CUDA is a backend, discovered through the driver API.** Execution
(M3) links the runtime only inside the optional CUDA backend target.

### Vulkan compute

**[verified]** Vulkan 1.4 promotes `VK_KHR_cooperative_matrix` (subgroup-level
matrix multiply) to core, alongside other promoted extensions such as
`VK_KHR_maintenance10` and `VK_KHR_compute_shader_derivatives`.

Reusable:

- SPIR-V is the only widely available vendor-neutral instruction format, so a
  Vulkan backend is the most plausible path to "same artifact, several
  vendors".
- Explicit memory types and allocation callbacks force the accounting model
  AvanT wants.

Unsuitable as the primary backend:

- The Vulkan memory model, descriptor management and pipeline creation are a
  large amount of machinery per operation.
- Optional features (64-bit floats, cooperative matrices, subgroup sizes) mean
  a portable artifact still needs per-device capability checks.
- Driver quality for compute-only workloads varies more than for CUDA/HIP.

Decision: **research-level candidate for a portable backend, not a v1
requirement.** The loader probe is implemented because it is cheap and
informative; device enumeration and execution are deferred.

### HIP / ROCm

**[verified]** HIP 7.x is current. HIP 7.0 changed the API in ways that are
incompatible with earlier releases and require recompilation. **[verified]**
`hipMallocManaged` provides managed memory, and system-allocated unified memory
requires `HSA_XNACK=1` plus an HMM-capable kernel driver; support differs by
architecture.

Reusable:

- The programming model is close enough to CUDA that one adapter shape serves
  both, with a thin translation layer.
- `hipGetDeviceCount` / `hipDeviceGetName` / `hipDeviceTotalMem` are stable
  enough for discovery, which is why the probe uses only those.

Unsuitable:

- Assuming ABI compatibility across ROCm releases. The 7.0 break is a concrete
  example; the probe therefore avoids version-specific structs.
- Treating unified memory as free capacity: without HMM the behaviour degrades
  to explicit copies, and with HMM a first touch can fault.

Decision: **HIP is a first-class backend for discovery now and execution at
M3, version-gated at runtime.**

### SYCL

**[verified]** SYCL 2020 (revision 13) defines Unified Shared Memory with
device, host and shared allocations. **[verified]** AdaptiveCpp implements
SYCL 2020 across CPU, NVIDIA and AMD backends with a single-pass LLVM JIT, and
documents that shared USM quality depends on driver and hardware support
(system-level USM exists on some architectures).

Reusable:

- The USM taxonomy (host/device/shared) maps directly onto AvanT memory
  domains.
- SYCL is a plausible *input* format for users who already write SYCL.

Unsuitable as AvanT's internal model:

- SYCL is a compile-time programming model. There is no runtime object to
  probe, so it cannot be part of a discovery report the way CUDA or HIP can.
- Supporting it requires adopting a compiler (AdaptiveCpp or oneAPI DPC++),
  which is a toolchain decision, not a library decision.
- Behaviour of shared USM varies enough that "portable" would be an
  overstatement without per-device measurement.

Decision: **no SYCL backend in v1.** The capability ledger records it as
`research` with the reason. If adopted later, it enters as a Tier-3 compiler
integration, not as a runtime probe.

### LLVM

**[verified]** ORC provides lazy compilation through lazy-reexports, with
`LLLazyJIT` and `CompileOnDemandLayer` compiling functions on first call.

Reusable:

- ORC is the strongest option if AvanT ever needs in-process CPU code
  generation with lazy specialization.
- LLVM's NVPTX and AMDGPU targets are the obvious path to generating device
  code from a single IR.

Unsuitable as a v1 dependency:

- Build time and binary size are large; ABI compatibility with system LLVM is
  fragile.
- Owning an IR and a code generator is the single most expensive decision
  available to this project. It should be made only if Tier-1 and Tier-2
  integration demonstrably fail.

Decision: **no LLVM dependency in v1.** Recorded as the leading candidate for
Tier-3 code generation.

## 3. Architectural references

### Apache TVM

**[verified]** TVM's current architecture separates Relax (graph-level IR and
dataflow), a register-based Relax VM that orchestrates rather than computes,
and TensorIR for kernels. **[verified]** BYOC is a four-stage pipeline:
register patterns, partition the graph into composite functions, run codegen,
and dispatch to the backend at runtime through a JSON runtime module.

What AvanT takes:

- The separation between "what to compute" and "how to run it" — mirrored in
  AvanT's `ComputePlan` versus runtime execution.
- BYOC's partitioning idea: a backend declares which operations it can take,
  and the rest stays with the default path. This is the model for AvanT's
  backend manifests.

What AvanT does not take:

- TVM's IR stack. AvanT does not compile models; adopting Relax would make
  AvanT a TVM fork in all but name.

### IREE

**[verified]** IREE lowers through `flow` (dispatch formation) → `stream`
(explicit asynchronous scheduling, placement on targets, concurrency) → `hal`
(device queues, buffers, 3D workgroup dispatch).

What AvanT takes:

- The `stream`/`hal` split is the closest existing articulation of AvanT's
  planner/runtime boundary: placement and concurrency decisions are made
  before device-specific resources are materialized.
- HAL's explicit buffer and queue model confirms the choice to make transfers
  and ownership explicit.

What AvanT does not take:

- Embedding IREE's runtime or HAL. That would make AvanT a wrapper around a
  much larger system and would not provide the per-allocation accounting
  AvanT needs.

### Memory management

**[verified]** Vulkan Memory Allocator (VMA 3.3.0, MIT, single-header) provides
suballocation of large `VkDeviceMemory` blocks, dedicated allocations for large
resources, and budget-aware placement.

What AvanT takes:

- Block/suballocation with size classes, dedicated allocations above a
  threshold, and a hard budget per pool.
- The lesson that fragmentation policy must be observable: a pool that cannot
  explain its free space cannot be trusted.

What AvanT does not take:

- A dependency on VMA. It is Vulkan-specific; AvanT needs the same policy over
  CUDA VMM, HIP and host memory.

## 4. Isolation mechanisms

**[verified]** NVIDIA's MIG user guide compares concurrency mechanisms:

| | Streams | MPS | MIG |
| --- | --- | --- | --- |
| Partition type | single process | logical | physical |
| Max partitions/clients | unlimited | 48 | 7 |
| SM performance isolation | no | yes, by percentage | yes |
| Memory protection | no | yes | yes |
| Memory bandwidth QoS | no | no | yes |
| Error isolation | no | no | yes |

**[verified]** MPS and MIG can be combined, with one MPS control daemon per MIG
device.

Consequences for AvanT:

- The isolation ladder is grounded in these differences, not invented.
- `shared_sm_percentage` maps to MPS's active-thread percentage; it bounds
  compute interference but not memory bandwidth and not errors.
- Only `physical_partition` (MIG) and `exclusive` can be described as providing
  error isolation. Anything below that is a performance-sharing mechanism, not
  a security boundary.
- MIG geometries are fixed by the hardware and driver. AvanT cannot create an
  arbitrary partition, so a request for a partition size the device does not
  expose must be rejected. **[assumption]** MIG availability is limited to
  specific data-center products; this must be verified per SKU before AvanT
  advertises partition support for a device.

## 5. Decisions summary

| Decision | Choice | Main alternative rejected |
| --- | --- | --- |
| Language | C++23 | C++26 now (toolchain maturity) |
| Build | CMake + presets + Ninja | Bazel (toolchain burden) |
| Vendor linkage | `dlopen` for discovery; optional link for execution | Link CUDA/ROCm in core |
| Kernel strategy | Artifact-based (Tier 2) + library dispatch (Tier 1) | Own IR/compiler now |
| Portable GPU path | Research Vulkan/SPIR-V | Declare SYCL portable |
| Compiler | None in v1; LLVM as Tier-3 candidate | LLVM dependency now |
| Memory policy | In-house pools over vendor primitives | Depend on VMA |
| Isolation model | Explicit ladder validated at admission | Assume best-effort sharing |
| Evidence | Capability ledger enforced by tests | README claims |

## 6. What AvanT implements independently

These are the pieces the surveyed projects do not provide as a coherent set,
and they are the reason AvanT exists:

1. A capability ledger where a claim cannot exist without reproducible
   evidence, and where documentation drift fails a test.
2. Quota validation that makes "no invented capacity" an executable invariant
   rather than a slogan.
3. Isolation requirements as a first-class, validated scheduling constraint.
4. Reports that separate maturity from availability and carry explicit
   non-claims.
5. Measurement provenance (`measured`, `modelled`, `simulated`) as part of the
   data model, not a documentation convention.

## 7. Open research items

| Item | Why it matters | Next step |
| --- | --- | --- |
| Artifact compatibility validation | A cubin for sm_80 on sm_90 may fail at load, not at validation | Prototype a validator at M3 |
| Managed memory accounting | Oversubscription fails at access time, not allocation time | Measure fault behaviour on available hardware |
| MPS SM% as a real QoS knob | It bounds compute, not bandwidth | Benchmark interference at M4 |
| Cross-vendor SPIR-V viability | Determines whether one artifact can run on several vendors | Build a minimal matrix-multiply at M3 |
| Clock domains and timer overhead | Determines whether measurements are comparable | Calibrate at M4 |

## Sources

Primary documentation consulted (December 2026):

- NVIDIA, CUDA Toolkit 13.3 release notes —
  <https://docs.nvidia.com/cuda/archive/13.3.0/cuda-toolkit-release-notes/index.html>
- NVIDIA, CUDA Programming Guide, stream-ordered memory allocator —
  <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/stream-ordered-memory-allocation.html>
- NVIDIA, CUDA Programming Guide, compute fabric transport (VMM) —
  <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/compute-fabric-transport.html>
- NVIDIA, Extended GPU Memory —
  <https://docs.nvidia.com/cuda/archive/13.2.0/cuda-c-programming-guide/egm.html>
- NVIDIA, MIG user guide, concepts —
  <https://docs.nvidia.com/datacenter/tesla/mig-user-guide/latest/concepts.html>
- NVIDIA, MIG user guide, MIG with MPS —
  <https://docs.nvidia.com/datacenter/tesla/mig-user-guide/latest/getting-started-with-mig.html>
- NVIDIA, Multi-Process Service —
  <https://docs.nvidia.com/deploy/mps/index.html>
- Khronos, Vulkan 1.4 feature proposal —
  <https://docs.vulkan.org/features/latest/features/proposals/VK_VERSION_1_4.html>
- Khronos, Vulkan tutorial, cooperative matrices —
  <https://docs.vulkan.org/tutorial/latest/Advanced_Vulkan_Compute/09_Specialized_Math/01_introduction.html>
- AMD, HIP unified memory management —
  <https://rocm.docs.amd.com/projects/HIP/en/latest/how-to/hip_runtime_api/memory_management/unified_memory.html>
- Khronos, SYCL 2020 specification (revision 13) —
  <https://registry.khronos.org/SYCL/specs/sycl-2020/html/sycl-2020.html>
- AdaptiveCpp documentation —
  <https://github.com/AdaptiveCpp/AdaptiveCpp>
- Apache TVM, design and architecture —
  <https://tvm.apache.org/docs/arch/index.html>
- Apache TVM, external library dispatch (BYOC) —
  <https://tvm.apache.org/docs/arch/external_library_dispatch.html>
- IREE, Stream dialect —
  <https://iree.dev/reference/mlir-dialects/Stream>
- IREE, HAL dialect —
  <https://iree.dev/reference/mlir-dialects/HAL>
- LLVM, ORC design and implementation —
  <https://llvm.org/docs/ORCv2.html>
- ISO C++ trip reports, C++26 completion —
  <https://herbsutter.com/category/c>
- CMake documentation —
  <https://cmake.org/cmake/help/latest/>
- AMD GPUOpen, Vulkan Memory Allocator —
  <https://gpuopen.com/vulkan-memory-allocator>
