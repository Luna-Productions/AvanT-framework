# Licensing

AvanT is licensed under the **Apache License 2.0** (`LICENSE`).

This document is an engineering summary, not legal advice. Before distributing
binaries that link vendor runtimes, get a legal review.

## Why Apache-2.0

| Property | Why it matters here |
| --- | --- |
| Permissive | Companies can adopt AvanT without changing their own licensing |
| Explicit patent grant | Important for a framework that may implement published techniques |
| Patent retaliation clause | Deters contributors from asserting patents against users |
| Compatible with the reference projects | TVM, IREE, LLVM and AdaptiveCpp are Apache-2.0 (LLVM with the LLVM exception), VMA is MIT |
| Attribution requirements are manageable | A `NOTICE` file if third-party code is ever vendored |

Alternatives considered: MIT (simpler, no patent grant), BSL-1.0 (simpler, no
patent grant), MPL-2.0 (file-level copyleft, more friction for adopters).

## Third-party code policy

1. **No third-party runtime dependency in the core build.** The core library
   depends only on the C++ standard library. This keeps licensing simple and
   the build auditable.
2. **Optional backends may link vendor runtimes**, but only inside the backend
   target, behind an explicit CMake option, and with the license recorded here.
3. **Vendored code requires an ADR** naming the version, the license, the
   commit hash, and the reason a dependency is insufficient.
4. **No redistribution of vendor toolchains.** AvanT must not bundle CUDA
   toolkit components, ROCm libraries or driver binaries.

## Vendor runtimes and drivers

| Component | License / terms | How AvanT uses it |
| --- | --- | --- |
| NVIDIA CUDA driver (`libcuda.so`) | NVIDIA driver license; redistributed by NVIDIA, not by AvanT | Loaded at runtime with `dlopen`; never bundled |
| NVIDIA CUDA Toolkit / runtime | NVIDIA CUDA Toolkit EULA | Optional link in the CUDA backend at M3; not redistributed |
| AMD HIP runtime (`libamdhip64`) | MIT (ROCm project) | Loaded at runtime; optional link for execution at M3 |
| Vulkan loader and headers | Apache-2.0 (Khronos) | Loader loaded at runtime; headers only if a Vulkan backend is built |
| SYCL implementations | Apache-2.0 with LLVM exception (AdaptiveCpp), oneAPI runtime licenses | Not used in v1 |
| Vulkan Memory Allocator | MIT | Reference only; not vendored |

Because discovery uses `dlopen` and never links these libraries, the 0.1.0
build has no vendor license obligation beyond the Apache-2.0 terms of AvanT
itself.

## Contributions

Contributions are accepted under the Apache-2.0 license. The project uses the
Developer Certificate of Origin (DCO): every commit carries
`Signed-off-by: Name <email>`. A contributor license agreement is not required
unless Neko AI later needs one for a specific integration.

## Documentation and specification text

- Documentation in this repository is Apache-2.0, same as the code.
- Quotations from vendor documentation are short, attributed and linked. Do not
  copy specification text into the repository.

## Trademarks

CUDA, NVIDIA, ROCm, AMD, Vulkan and Khronos are trademarks of their respective
owners. AvanT uses these names only to describe interoperability. It does not
claim endorsement, and it must not use vendor logos in a way that suggests
certification.
