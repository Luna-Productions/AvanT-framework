# ADR-0004: Artifact-based execution, no IR or compiler in v1

- Status: accepted
- Date: 2026-12-05
- Deciders: Neko AI

## Context

A compute framework eventually has to answer: what does a "workload" look like
to the scheduler?

Two answers are possible:

1. **Own the program representation.** Define an IR, lower it, optimize it,
   generate code per target. This is what TVM, IREE, XLA and Triton do. It is
   powerful, and it is a multi-year compiler project that would consume all of
   AvanT's capacity before the first workload runs.
2. **Consume what other tools produce.** Accept precompiled artifacts (cubin,
   PTX, fatbin, SPIR-V, native functions) and library calls, validate that they
   match the device, allocate correctly, and schedule them.

The brief for AvanT is compute configuration, allocation and scheduling — not
compilation. The hardest part of the problem, and the part vendors do not
solve, is knowing what the machine really offers and enforcing it.

## Decision

Execution uses three tiers, implemented in order:

- **Tier 1 (M2/M3): library dispatch.** Nodes call vendor or portable libraries
  (BLAS, DNN, oneDNN) with explicitly owned buffers.
- **Tier 2 (M3): precompiled artifacts.** A `KernelArtifact` carries backend,
  format, entry point, target architecture, argument schema and required
  features. AvanT validates compatibility before launch. Compilation happens
  outside AvanT.
- **Tier 3 (research): compiler integration.** TVM, IREE or an MLIR/LLVM
  pipeline emits artifacts AvanT consumes, or AvanT grows code generation.

Tier 3 requires a new ADR with a measured justification: a workload that
Tier 1 and Tier 2 cannot serve, and evidence that integration is insufficient.

The execution unit is an `OpGraph`: a DAG of launches, library calls, copies,
memsets and barriers over explicitly owned buffers with explicit dependencies.
There are no implicit copies or synchronizations.

## Consequences

Positive:

- The first real execution can ship in M1b/M3 without a compiler.
- AvanT stays compatible with whatever toolchain a user already has.
- The scheduler and accounting work is independent of the codegen strategy, so
  it does not need to be rewritten if Tier 3 happens.

Negative:

- AvanT cannot fuse or optimize across operations. Users must bring optimized
  kernels or rely on libraries.
- Artifact compatibility validation becomes a core responsibility; a wrong
  cubin is a driver-level failure if validation is incomplete.
- "Portable" means "portable API", not "one binary everywhere". SPIR-V is the
  only candidate for that and remains a research item.

## Alternatives considered

| Alternative | Rejected because |
| --- | --- |
| Own IR and codegen from day one | Dominates the project; duplicates TVM/IREE; delays any execution |
| Adopt TVM's Relax/TIR as the internal representation | Makes AvanT a TVM fork; inherits its release cadence and assumptions |
| Embed IREE's HAL | HAL is a whole runtime; would not provide AvanT's accounting model |
| Interpreted kernels only (no artifacts) | Too slow for AI workloads; would make performance claims meaningless |

## Follow-up

- M3 prototype: validate a cubin/PTX artifact against a device before launch,
  and return a structured error when architecture or features do not match.
- M3 research spike: run one matrix-multiply kernel as SPIR-V on two vendors to
  test whether cross-vendor artifacts are realistic.
- Revisit Tier 3 at M4 with measured data on Tier 1/2 coverage.
