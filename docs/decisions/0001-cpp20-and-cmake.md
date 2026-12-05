# ADR 0001: C++20 baseline and CMake

- **Status:** accepted
- **Date:** 2026-12-05

## Context

AvanT is a new C++ framework with no legacy code. The current ISO C++ standard is C++23, but
compiler, standard-library and ABI support for newer features varies across Linux, Windows and
vendor toolchains. The build must be reproducible and packageable.

## Decision

Use C++20 as the public language baseline and CMake 3.20+ with presets and target-based
dependencies. C++23 features may be used only behind a documented toolchain check. C++26 is not
a target.

## Consequences

- Broad compiler support and a stable set of modern features.
- Some newer standard-library facilities are unavailable; use documented alternatives.
- Public headers must compile on GCC, Clang and MSVC.
- CMake exports `AvanT::core`, `AvanT::hardware` and `AvanT::scheduler`.
- No global compiler flags; warnings are applied per target.

## Alternatives considered

- C++23 baseline: rejected for toolchain and ABI variability at project start.
- C++17 baseline: rejected because it lacks concepts/ranges and would make the API less clear.
- Bazel/Meson: deferred; CMake is the most portable baseline for C++ consumers.
