# ADR 0007: AHNR engine and C ABI for Angius

- **Status:** accepted
- **Date:** 2026-12-10
- **Supersedes:** the CLI-first integration assumption in ADR 0002

## Context

AvanT is no longer a command-line product. Its mission is AHNR — Artificial
Hardware, Not Real: software-defined computational hardware modeled,
constructed and accounted for over measured physical capacity.

A separate Rust project, Angius, owns the complete virtual-computer environment:
guest operating systems, kernels, desktop sessions and the user-facing virtual
machine. Angius needs a native, language-independent boundary into AvanT that
does not depend on subprocesses, CLI output or C++ ABI details.

The existing C++20 modules already cover host discovery, memory, scheduling,
fabric, device models, construction, compute, runtime, evolution and Python
bindings. Replacing them would discard working, tested behavior.

## Decision

1. Keep C++20 and CMake as the implementation language and build system.
2. Keep pybind11 as the official Python integration.
3. Remove the `avant` CLI, its logo, argument parsing, completion, npm
   launchers, shell installer and CLI-only distribution tests.
4. Add `avant::ahr` as the AHNR contract and facade over the existing
   construction, device, fabric, runtime, compute and scheduler modules. It does
   not duplicate their implementations.
5. Add a versioned C ABI in `include/avant/capi/avant.h`, built as
   `avant_capi` (`AvanT::capi`). It uses opaque handles, ABI version
   negotiation, `struct_size` growth rules, explicit status mapping and
   caller-owned strings.
6. Expose capability discovery, AHNR validation, machine build, capacity
   reporting and execution through the C ABI. Features without a backend are
   rejected rather than exposed as placeholder functions.
7. Keep the four capacity concepts separate: physical host capacity,
   artificial guest-visible capacity, backing capacity and measured execution
   performance.
8. Keep overcommitment opt-in. Unbacked capacity is reported as unavailable and
   never silently allocated.

## Consequences

- Angius can link the shared library directly and call a stable-for-this-release
  C surface without invoking a subprocess.
- The C++ and Python APIs continue to work. The C ABI is additive.
- The C ABI is version 1 and tested on Linux x86_64. macOS and Windows build it
  in CI; their runtime fixtures are not yet verified. No broader stability claim
  is made.
- The repository no longer ships a user-facing command, so operational behavior
  is consumed through libraries and versioned JSON reports.
- A future remote execution backend may use the same contracts, but cloud
  provisioning, tenancy, billing and hosting remain outside AvanT.
