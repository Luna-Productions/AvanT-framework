# AvanT architecture

**Status:** `0.5.0` is the current release. The 0.4.0 baseline introduced the
AHNR engine, the `avant.ahr/v1` machine contract and the versioned C ABI for
Angius. `0.5.0` adds effective CPU-quota handling, deterministic validation,
measured peak-RSS/thread-utilization evidence, C ABI handle-registry hardening,
Android arm64 cross-build evidence and a published CPU reference baseline. The
measured host discovery, host-memory engine, construction compiler, tensor
compute engine and experimental evolution engine are preserved. Physical GPU
discovery is implemented as a read-only report on Linux; GPU execution, storage
backing, distributed capacity and a local daemon remain unavailable or proposed.

## 1. Identity

AvanT is the software infrastructure for **AHNR — Artificial Hardware, Not
Real**. AHNR is computational hardware created and managed through software
rather than additional physical hardware. AvanT models, configures, constructs,
accounts for and exposes artificial CPUs, RAM, GPUs, VRAM, storage profiles,
interconnects and execution backends.

AvanT is one project in the Luna Productions ecosystem. **Angius** is a separate
Rust project that owns the complete virtual-computer environment: guest
operating systems, kernels, desktop sessions and the user-facing virtual machine.
AvanT owns the artificial-hardware engine that Angius consumes. AvanT does not
boot guests, implement a Linux distribution, manage desktop sessions or provide a
cloud control plane.

```mermaid
flowchart LR
    Angius["Angius (Rust)\nvirtual computer environment"] -->|C ABI| AvanT
    Python["Python applications"] -->|pybind11| AvanT
    TypeScript["TypeScript applications"] -->|Koffi FFI| AvanT
    Rust["Rust applications"] -->|safe crate| AvanT
    CSharp["C# applications"] -->|P/Invoke| AvanT
    Native["C++ applications"] -->|C++ headers| AvanT
    subgraph AvanT["AvanT AHNR engine"]
      AHR["ahr\nmachine contract + capacity"]
      Construction["construction\ncompile + execute"]
      Hardware["hardware\nphysical discovery"]
      Memory["memory\nhost backing"]
      Compute["compute\nkernels"]
    end
    AHR --> Construction
    Construction --> Hardware
    Construction --> Memory
    Construction --> Compute
```

## 2. Module map

| Module | Responsibility | Depends on | 0.5.0 status |
| --- | --- | --- | --- |
| `core` | Status, `Result<T>`, JSON, time and version primitives | Nothing | Implemented |
| `hardware` | Measured physical CPU, CPU features, affinity, cgroup, host-memory and physical GPU discovery | `core` | Implemented on Linux/macOS/Windows; GPU discovery is Linux-only and read-only |
| `memory` | Host allocation, alignment, current/peak accounting | `core` | Host domain implemented; other domains unavailable |
| `scheduler` | Operation registry, request documents and advisory feasibility | `core`, `hardware` | Implemented as advisory planning |
| `fabric` | Logical capacity pools and memory domains over measured capacity | `core`, `hardware` | Implemented as a measured report |
| `device` | Artificial device model, profiles and builder | `core`, `fabric`, `scheduler` | CPU device executable; GPU device unavailable |
| `construction` | `avant.architecture/v1` parsing, compilation, registry and execution validation | `core`, `device`, `memory`, `runtime`, `compute` | CPU-backed and software-GPU devices implemented |
| `compute` | Typed tensors, operation catalog, workload graphs and CPU kernels | `core`, `memory`, `runtime` | Implemented on CPU |
| `evolution` | Candidate generation, measured comparison and recommendation | `construction`, `runtime` | Experimental |
| `runtime` | CPU lifecycle, cancellation, timeout and process-local reservations | `core`, `hardware`, `memory` | Implemented |
| `ahr` | **AHNR machine contract, validation, capacity accounting, build and execute facade** | `construction`, `device`, `fabric`, `runtime`, `compute`, `scheduler` | Implemented |
| `capi` | Versioned C ABI with opaque handles and JSON reports | `ahr` | Implemented for Linux x86_64; other platforms build in CI |
| `python` | pybind11 bindings over discovery, AHNR, construction, compute, runtime and evolution | `ahr`, `construction`, `compute`, `runtime`, `evolution` | Implemented on Linux x86_64 |

The `ahr` module is a facade and contract layer. It does not duplicate the
construction compiler or the compute engine. It maps an AHNR machine document
onto `avant.architecture/v1`, applies capacity policy, and delegates compilation
and execution to the existing modules.

### Why `hardware` and `backends` are separate

Discovery answers **what exists**. A backend answers **how to execute on it**.
Merging them would force every discovery path to link a vendor runtime and would
make a capability report impossible on a machine without the corresponding SDK.

### Why CPU/GPU engines are not top-level modules

CPU and GPU are backend families, not separate copies of the scheduler, memory
engine and runtime. One resource model and one execution lifecycle serve both.

## 3. Four capacity concepts

AvanT never mixes these concepts in a single field.

| Concept | Meaning | Example |
| --- | --- | --- |
| **Physical host capacity** | Resources measured on the host | 8 logical cores, 15 GiB available RAM |
| **Artificial (guest-visible) capacity** | Resources the AHNR configuration presents | 64 vCPUs, 1 TiB RAM, 8 GiB VRAM |
| **Backing capacity** | Resources that actually support the artificial machine | 4 worker threads, 15 GiB host memory |
| **Execution performance** | Measured behavior of the real backend | wall time, CPU time, checksum, peak RSS |

```mermaid
flowchart TD
    Host["Measured host\nphysical capacity"] --> Validate
    Spec["avant.ahr/v1\nartificial capacity"] --> Validate
    Validate["validate_machine_spec"] --> Policy{"Overcommit\npolicy"}
    Policy -->|reject| Reject["Reject unbacked capacity"]
    Policy -->|allow| Backed["Clamp to backed capacity\nreport unavailable bytes"]
    Backed --> Build["build_machine"]
    Build --> Compile["construction::compile_architecture"]
    Compile --> Execute["execute_machine"]
    Execute --> Measure["Measured execution report"]
```

Rules:

1. Virtual CPUs are artificial. Worker threads are backed and never exceed the
   measured effective CPU capacity.
2. Artificial memory may exceed backing only under an explicit `overcommit`
   policy. Unbacked bytes are reported as `unavailable`, never silently
   allocated.
3. Software VRAM is host-backed software emulation. It is never reported as
   physical device memory or GPU acceleration.
4. A configured machine is not operational until compilation and execution
   validation succeed.
5. A software device carries `provenance = software` and
   `software_emulation = true`.

## 4. AHNR machine lifecycle

```text
avant.ahr/v1 document
  -> parse_machine_spec
  -> validate_machine_spec (measured host + capacity policy)
  -> build_machine
       -> derive avant.architecture/v1 with backed sizes
       -> construction::compile_architecture
       -> avant.ahr-build/v1 (accepted or rejection report)
  -> execute_machine
       -> measured avant.execution/v1 report
```

- `validate_machine_spec` always returns a report, including configured, backed
  and unavailable capacity.
- `build_machine` returns an ok result with `accepted=false` for a rejected
  machine, so callers can inspect every error.
- `execute_machine` refuses a machine that was not accepted.

See [ahr-engine.md](ahr-engine.md) for the document format and validation rules.

## 5. C ABI

The C ABI is the integration boundary for Angius. It is a versioned `extern "C"`
surface in `include/avant/capi/avant.h`, built as `libavant.so` /
`avant.dll` by the `avant_capi` target.

- Opaque handles: `avant_engine` and `avant_machine`.
- Version: `AVANT_CAPI_ABI_VERSION` and `avant_capi_abi_version()`.
- Structures that may grow carry `struct_size` and `abi_version`.
- Every returned string is owned by the caller and released with
  `avant_string_free()`.
- Errors use `avant_status` and a caller-provided `avant_error`.
- No C++ exception crosses the boundary.
- No STL type, `std::string` or C++ class is exposed.

The ABI exposes capability discovery, AHNR validation, machine build, capacity
reporting and execution. Features that are not implemented are rejected rather
than exposed as fake functions.

The TypeScript, Rust and C# wrappers consume this ABI. The Python extension
uses pybind11 over the C++ API. None of them spawns a subprocess or implements a
second engine. See
[bindings/README.md](../bindings/README.md) and
[c-abi.md](c-abi.md) for the full function list and usage.

## 6. Angius boundary

| AvanT owns | Angius owns |
| --- | --- |
| Artificial CPU, RAM, GPU, VRAM and storage profiles | Guest OS image, boot loader and kernel |
| Capacity validation and accounting | Guest device discovery and drivers |
| Construction and execution backends | Desktop environment and user session |
| Versioned JSON contracts and C ABI | Virtual-machine user interface |
| Measured execution evidence | Guest lifecycle and snapshot policy |

Angius calls the C ABI in-process or through a dynamic library. It must not
invoke an AvanT subprocess or parse CLI output; the CLI has been discontinued.

## 7. Public contracts

| Contract | Status | Purpose |
| --- | --- | --- |
| `avant.capabilities/v1` | Implemented | Measured host capabilities, including CPU features and physical GPU summary |
| `avant.hardware-gpu/v1` | Implemented on Linux | Read-only physical GPU inventory; never a VRAM or execution claim |
| `avant.fabric/v1` | Implemented | Logical pools over measured capacity |
| `avant.device/v1` | Implemented | Artificial device model |
| `avant.profile/v1` | Implemented | Hardware profiles |
| `avant.build/v1` | Implemented | Profile/device validation |
| `avant.plan/v1` | Implemented | Advisory feasibility |
| `avant.execution/v1` | Implemented for CPU | Measured execution report |
| `avant.architecture/v1` | Implemented | Desired composable architecture |
| `avant.compiled/v1` | Implemented | Validated composition |
| `avant.workload/v1` | Implemented | Tensor operation graph |
| `avant.workload-execution/v1` | Implemented | Graph execution evidence |
| `avant.evolution/v1` | Experimental | Candidate search and recommendation |
| `avant.ahr/v1` | Implemented | AHNR machine specification |
| `avant.ahr-validation/v1` | Implemented | AHNR validation and capacity report |
| `avant.ahr-build/v1` | Implemented | AHNR build result |
| `avant.ahr-capacity/v1` | Implemented | Four-concept capacity report |
| C ABI v1 | Implemented | Native integration for Angius |
| `avant.capacity/v1` | Proposed | Multi-node capacity claims |
| `avant.system/v1` | Proposed | Composed multi-node system |

JSON is the first external contract because it is inspectable, language-neutral
and easy to version. C++ headers are for native users and are not a stable ABI.
The C ABI is explicitly versioned and is the native integration boundary.
Stability is scoped to the tested platform and ABI version; no broader promise
is made.

## 8. Non-goals

- Creating physical capacity.
- Implementing a Linux distribution, kernel, boot loader or desktop session.
- Managing guest operating-system sessions.
- Becoming a cloud provider, IaaS control plane, hosting platform or billing
  system.
- Providing a command-line product.
- Hiding resource limits behind automatic oversubscription.
- Reporting host RAM as VRAM or software emulation as physical acceleration.

## 9. Evolution rules

- Add a module only with an implementation, tests and a documented responsibility.
- Do not add a backend to the available list until it can discover and execute a
  test workload.
- Keep external schemas additive within a major version.
- Keep vendor headers out of public AvanT headers.
- Record architecture decisions in `docs/decisions/`.
- Do not reintroduce ZipCloud, tenancy, billing or cloud provisioning.
