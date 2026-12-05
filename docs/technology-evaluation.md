# Technology evaluation

**Status:** research report for the foundation. It records what was verified from primary
documentation and what AvanT decides to adopt, reference, defer or reject. It does not claim
that any proposed capability is implemented.

Accessed: 2026-12-05.

## 1. C++ and CMake

### Verified

- The current ISO C++ standard is C++23, formally ISO/IEC 14882:2024. C++26 work is in
  progress. Source: <https://isocpp.org/std/the-standard>.
- CMake exposes target language-standard controls through `CXX_STANDARD`,
  `CXX_STANDARD_REQUIRED`, `CXX_EXTENSIONS` and `target_compile_features` with `cxx_std_YY`
  features. Source: <https://cmake.org/cmake/help/latest/prop_tgt/CXX_STANDARD.html> and
  <https://cmake.org/cmake/help/latest/guide/tutorial/In-Depth%20CMake%20Target%20Commands.html>.

### Decision

- **Adopt C++20 as the baseline.** It provides concepts, ranges, `std::span`, designated
  initializers and improved constexpr support, while remaining widely available across GCC,
  Clang and MSVC. C++23 features may be used only behind a documented toolchain check.
- **Adopt CMake 3.20+ with presets.** Use target-based dependencies, no global compiler flags,
  `CMAKE_CXX_EXTENSIONS OFF`, and package export files.
- **Reject a C++-only ABI for external hosts.** C++ ABI compatibility across compilers and
  standard libraries is not reliable enough for a stable integration contract.

## 2. CUDA

### Verified

- CUDA distinguishes host memory, device memory, unified virtual addressing and unified
  memory. Managed memory can migrate between CPU and GPU, but it has explicit concurrency and
  access constraints; oversubscription of GPU memory is not allowed in the documented unified
  memory model. Source:
  <https://docs.nvidia.com/cuda/cuda-programming-guide/02-basics/understanding-memory.html>
  and <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/unified-memory.html>.
- Multi-GPU systems add peer-to-peer transfers, unified addressing, NVLink/GPU-Direct RDMA and
  communication libraries. Source:
  <https://docs.nvidia.com/cuda/cuda-programming-guide/03-advanced/multi-gpu-systems.html>.
- NVIDIA MIG can partition supported GPUs into isolated GPU instances with separate paths
  through the memory system. MIG partitioning is set up before application launch. Source:
  <https://docs.nvidia.com/datacenter/tesla/mig-user-guide/latest/introduction.html> and
  <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/green-contexts.html>.

### Reusable

- Explicit device discovery, memory domains, streams/events, peer access and topology.
- MIG as a real logical-device mechanism, subject to physical capacity limits.
- A well-defined error and context model for a GPU backend.

### Unsuitable as the only foundation

- CUDA is NVIDIA-specific. Making it the core would violate backend independence.
- Unified memory is not a general substitute for VRAM or a way to add capacity.

### Decision

**Proposed first GPU backend, not implemented.** Start with discovery and a minimal execution
path after the CPU runtime. Never report MIG instances as additional physical GPUs.

## 3. Vulkan Compute

### Verified

- Vulkan compute uses compute pipelines and `vkCmdDispatch`; compute is separated from the
  graphics pipeline. Shaders are expressed in SPIR-V. Source:
  <https://docs.vulkan.org/guide/latest/compute_shaders.html> and
  <https://docs.vulkan.org/tutorial/latest/11_Compute_Shader.html>.
- Vulkan exposes explicit memory allocation and command-buffer management; the application is
  responsible for GPU memory for resources. Source:
  <https://docs.vulkan.org/spec/latest/chapters/pipelines.html> and the Vulkan specification
  memory chapters.

### Reusable

- Vendor-neutral GPU execution across NVIDIA, AMD, Intel and mobile GPUs.
- Explicit command buffers, descriptors, memory types and synchronization.
- SPIR-V as a portable kernel artifact.

### Unsuitable as the first backend

- Higher implementation cost than CUDA for AI workloads.
- Driver and extension variability; performance depends heavily on the vendor implementation.
- No single ML operator ecosystem comparable to CUDA.

### Decision

**Deferred portability backend.** Use as a second or third GPU backend after CUDA, or earlier
if vendor neutrality is a hard requirement.

## 4. HIP

### Verified

- HIP is a C++ runtime API and kernel language for AMD GPUs, with a host/device execution model
  and explicit memory APIs such as `hipMalloc` and `hipMemcpy`. Source:
  <https://rocm.docs.amd.com/projects/HIP/en/latest/what_is_hip.html> and
  <https://rocm.docs.amd.com/projects/HIP/en/latest/understand/programming_model.html>.
- HIP is designed to be source-portable between AMD and NVIDIA GPUs, with vendor-specific
  limits and behavior.

### Reusable

- A CUDA-like programming model for AMD hardware.
- Explicit streams, events, memory and device management.

### Decision

**Deferred AMD backend.** Add after the backend contract is stable. Do not assume CUDA source
is automatically portable; test on both vendors.

## 5. SYCL

### Verified

- SYCL 2020 is a single-source C++ programming model for heterogeneous computing. Source:
  <https://registry.khronos.org/SYCL/specs/sycl-2020/html/sycl-2020.html>.
- SYCL implementations map to different backends and devices; portability and performance are
  implementation-dependent.

### Reusable

- A modern C++ model for host/device buffers, accessors and kernels.
- A possible path to CPU, GPU and FPGA vendors through one source language.

### Decision

**Research / deferred backend.** Evaluate after CUDA and HIP, or when a user requires a
single-source vendor-neutral kernel model. Do not make SYCL the core abstraction; it would
force a particular kernel language on every backend.

## 6. LLVM

### Verified

- LLVM is a compiler infrastructure with a well-specified IR, optimization passes, code
  generation and JIT support. Source: <https://llvm.org/docs/> and <https://llvm.org/>.
- LLVM is not a compute runtime, scheduler or memory manager.

### Reusable

- CPU code generation and JIT for a future CPU backend.
- Optional integration with MLIR-based compiler pipelines.
- Sanitizers and tooling for testing.

### Decision

**Optional CPU codegen dependency, not a core dependency.** Keep LLVM out of the first
milestone and out of public headers.

## 7. Apache TVM

### Verified

- TVM is a compiler stack with an IRModule/Relax/TIR pipeline and a runtime that loads and
  executes compiled artifacts.
- TVM's runtime defines a stable C API for frontends and uses `PackedFunc`/`Module` as its
  execution abstraction. The deployment runtime is intentionally small and can include
  device-specific driver modules. Source: <https://tvm.apache.org/docs/arch/index.html> and
  <https://tvm.apache.org/docs/arch/runtime.html>.

### Reusable

- The separation between compiler artifacts and a minimal runtime.
- A stable C-facing runtime boundary.
- The idea of a small, language-neutral execution interface.

### Unsuitable to copy

- TVM is an ML compiler with its own IR and scheduling model. AvanT is a compute framework and
  should not duplicate TVM's compiler.
- TVM's abstractions are optimized for its compiler pipeline, not for general resource
  accounting across vendors.

### Decision

**Reference architecture, not a dependency.** Consider consuming TVM-compiled artifacts in a
future backend integration, but do not make TVM required.

## 8. IREE

### Verified

- IREE provides a Hardware Abstraction Layer (HAL) as a common interface to different compute
  accelerators. The HAL design draws inspiration from modern GPU APIs and expects the compiler
  to plan object lifetime and scheduling while the driver remains a thin layer. Source:
  <https://iree.dev/developers/design-docs/cuda-hal-driver>.
- IREE runtime HAL drivers include local CPU, CUDA, HIP, Vulkan and Metal; compiler targets and
  runtime drivers are configured separately. Source:
  <https://iree.dev/guides/deployment-configurations>.
- IREE's compiler and runtime are separate; the runtime is standalone and the compiler emits
  VM bytecode plus embedded executables.

### Reusable

- A small device/command-buffer/executable model.
- Explicit separation of compiler target and runtime driver.
- Capability negotiation at module load time.

### Unsuitable to copy

- IREE is an MLIR compiler stack; AvanT should not adopt its IR or compiler pipeline as its
  identity.
- A full VM/bytecode layer is unnecessary for the first AvanT milestone.

### Decision

**Primary architectural reference for the backend boundary.** Do not copy the code or the
compiler stack. Adopt the principles: small HAL-like interface, explicit objects, separate
discovery and execution.

## 9. Heterogeneous memory approaches

| Approach | What it gives | Limit | AvanT decision |
| --- | --- | --- | --- |
| Explicit device allocation (CUDA/HIP/Vulkan) | Predictable placement and accounting | Manual transfers and lifetime | Adopt as the baseline model |
| Unified/managed memory | Migration convenience | Not extra VRAM; concurrency and oversubscription limits | Backend-specific option, never general capacity |
| Pinned/page-locked host memory | Faster transfers | Consumes host RAM; finite | Model as a host-memory pool |
| Peer memory / NVLink | Direct device-to-device access | Topology-dependent; not a merged pool | Model as a topology capability |
| Memory pools/arenas | Lower allocation overhead, less fragmentation | Fragmentation and lifetime complexity | Adopt in the memory engine |
| Transparent oversubscription | Apparent capacity | Performance cliffs and OOM risk | Reject as a default; require explicit policy |

## 10. Decision summary

| Technology | Decision | Reason |
| --- | --- | --- |
| C++20 | **Adopt** | Portable baseline with modern features |
| CMake 3.20+ | **Adopt** | Standard, target-based, packageable |
| CUDA | **Proposed first GPU backend** | Broad AI ecosystem; explicit device model |
| Vulkan Compute | **Defer** | Portable but costly; driver variability |
| HIP | **Defer** | AMD path after backend contract |
| SYCL | **Research** | Single-source model; implementation dependence |
| LLVM | **Optional** | Codegen/JIT, not runtime |
| TVM | **Reference** | Runtime/C API separation; do not duplicate compiler |
| IREE | **Reference** | HAL/backend boundary; do not copy stack |
| Unified memory | **Backend-specific** | Not additional VRAM |
| Oversubscription | **Reject by default** | Hidden performance and OOM risk |

## 11. References

- ISO C++: <https://isocpp.org/std/the-standard>
- CMake: <https://cmake.org/cmake/help/latest/prop_tgt/CXX_STANDARD.html>
- CUDA memory: <https://docs.nvidia.com/cuda/cuda-programming-guide/02-basics/understanding-memory.html>
- CUDA unified memory: <https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/unified-memory.html>
- CUDA multi-GPU: <https://docs.nvidia.com/cuda/cuda-programming-guide/03-advanced/multi-gpu-systems.html>
- MIG: <https://docs.nvidia.com/datacenter/tesla/mig-user-guide/latest/introduction.html>
- Vulkan compute: <https://docs.vulkan.org/guide/latest/compute_shaders.html>
- Vulkan pipelines: <https://docs.vulkan.org/spec/latest/chapters/pipelines.html>
- HIP: <https://rocm.docs.amd.com/projects/HIP/en/latest/what_is_hip.html>
- HIP programming model: <https://rocm.docs.amd.com/projects/HIP/en/latest/understand/programming_model.html>
- SYCL 2020: <https://registry.khronos.org/SYCL/specs/sycl-2020/html/sycl-2020.html>
- LLVM: <https://llvm.org/docs/>
- TVM architecture: <https://tvm.apache.org/docs/arch/index.html>
- TVM runtime: <https://tvm.apache.org/docs/arch/runtime.html>
- IREE CUDA HAL: <https://iree.dev/developers/design-docs/cuda-hal-driver>
- IREE deployment: <https://iree.dev/guides/deployment-configurations>

## GPU backend acceptance gate (unimplemented)

No GPU backend is compiled or tested. The first backend remains **proposed**. To move it to
implemented, the repository needs all of the following in the target environment:

- a supported GPU and a matching driver/SDK;
- device enumeration with a stable device identifier;
- capability and device-memory discovery that does not add MIG instances to physical capacity;
- device allocation and release through the memory-domain abstraction;
- a real test kernel with a CPU-reference comparison;
- measured execution and failure handling;
- a hardware-gated automated test that is reported as skipped, not passed, when the GPU is absent.

Until those conditions are met, GPU requests are rejected and GPU/VRAM capacity is not reported.
Vulkan, HIP and SYCL remain deferred alternatives; CUDA is the proposed first backend because of
AI ecosystem coverage, not because it is implemented.
