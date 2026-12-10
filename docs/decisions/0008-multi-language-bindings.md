# ADR 0008: Multi-language bindings over the C ABI

- **Status:** accepted
- **Date:** 2026-12-10
- **Builds on:** ADR 0007 (AHNR engine and C ABI)

## Context

AvanT's primary implementation is C++20, and Python is served by a pybind11
extension. Consumers increasingly use TypeScript, Rust and C#. Those consumers
must not reimplement the AHNR engine, link against C++ ABI details or invoke a
CLI subprocess.

The C ABI already defines opaque handles, version negotiation, status mapping,
string ownership and the AHNR operations. It is the appropriate stable boundary
for additional languages.

## Decision

1. Keep C++20 and pybind11 as the primary implementation and Python integration.
2. Add TypeScript, Rust and C# wrappers over the versioned C ABI.
3. Keep every wrapper thin:
   - no engine implementation in the wrapper;
   - no subprocess or CLI dependency;
   - no native download or install-time script;
   - native handles owned by the language's lifetime mechanism;
   - native strings released with `avant_string_free`;
   - `avant_status` mapped to a typed language error.
4. Check `avant_capi_abi_version()` before creating an engine and fail closed on
   a mismatch.
5. Preserve the `avant.ahr-build/v1` report for a rejected machine. A rejected
   machine is a normal result, not a transport error.
6. Package the wrappers as source packages for now. They require the native
   archive or a local build and do not bundle `libavant`.
7. Test the wrappers against the real native library on Linux x86_64. Do not
   claim macOS or Windows runtime verification until those jobs exist.

## Consequences

- TypeScript uses Koffi FFI, Rust uses `extern "C"` with RAII, and C# uses
  P/Invoke with `SafeHandle`.
- The wrappers share the C ABI's limits: ABI v1, in-process execution and no
  additional thread-safety guarantees.
- A future published package may add platform-native assets, but that requires a
  separate distribution decision and tested artifacts.
- Python remains a pybind11 extension because it already exposes the richer C++
  surface; the C ABI is still the contract for non-Python languages.
