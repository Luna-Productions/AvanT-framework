# ADR-0001: C++23 and a dependency-free CMake build

- Status: accepted
- Date: 2026-12-05
- Deciders: Neko AI

## Context

AvanT is a C++ framework that must be adoptable by external teams, auditable,
and buildable on a clean machine. The language baseline determines which
standard-library facilities are available; the build system determines how much
work an adopter must do before the first successful compile.

C++26 completed technical work in March 2026, but standard-library and compiler
support for its headline features (static reflection, contracts, senders) is
still uneven across the compilers AvanT must support.

## Decision

1. **C++23 is the language baseline.** Use `std::expected` for fallible APIs,
   `std::span` for buffer views, `std::to_chars` for locale-independent
   formatting, and concepts where they improve diagnostics.
2. **CMake 3.28+ with presets and Ninja.** Presets are the documented workflow;
   the Makefile generator is supported.
3. **No mandatory third-party dependency.** The core library uses only the
   standard library. `FetchContent` is permitted only for development tooling,
   with pinned commit hashes.
4. **Warnings are errors in development and CI** (`-Wall -Wextra -Wpedantic
   -Wconversion -Wsign-conversion -Wshadow ...`).

## Consequences

Positive:

- Adopters need a compiler, CMake and Ninja. Nothing else.
- The build works offline and in restricted CI environments.
- `std::expected` removes the need for a `Result` library and its licensing.

Negative:

- C++26 features that would simplify the scheduler (senders) and serialization
  (reflection) are unavailable until a later revision.
- GCC 13+ / Clang 17+ is a relatively new floor; older enterprise toolchains
  cannot build AvanT yet.

## Alternatives considered

| Alternative | Rejected because |
| --- | --- |
| C++20 | No `std::expected`, no `std::mdspan`; would require a utility library or error-code plumbing everywhere |
| C++26 | Toolchain support is not broad enough in 2026; revisit at M4 |
| Bazel | Large toolchain requirement for library consumers |
| Header-only library | Slower builds, harder to keep ABI and implementation details private |

## Follow-up

- Re-evaluate C++26 at M4 (tracked as Q9 in `docs/risks.md`).
- If a dependency becomes necessary, it requires a new ADR naming version,
  license and reason.
