# Testing strategy

The purpose of the test suite is to make capability claims checkable, not to
maximise coverage numbers.

## Layers

| Layer | What it proves | Example |
| --- | --- | --- |
| Unit | A function or invariant behaves as documented | `device_catalog.rejects_overcommit` |
| Contract | A probe's behaviour is correct on the machine actually running it | `backends.cuda_absent_reports_unavailable` |
| Schema | A machine-readable output stays compatible | `cli.json_schema` |
| Consistency | Documentation and code cannot drift | `capability.docs_in_sync` |
| Sanitizer | No memory or threading defects on the paths exercised | ASan/TSan CI jobs |

## Rules

1. **Real code paths, no mocks by default.** The host probe reads real
   `/proc` and `/sys`; the backend probes call the real dynamic loader. The
   absence of a driver is a contract (`unavailable`, with a reason), so it is
   tested rather than mocked away.
2. **Conditional assertions must still assert.** A test that runs on a machine
   without CUDA checks that the unavailable path reports zero devices and a
   non-empty detail. A test that runs with CUDA checks that at least one device
   was enumerated and that each device has a name and a kind.
3. **A test must be able to fail.** If deleting the implementation would not
   fail the test, the test is documentation, not verification.
4. **One behaviour per case.** CTest case names are referenced by capability
   evidence, so they are stable identifiers.
5. **No wall-clock thresholds in correctness tests.** Timing is measured in
   benchmarks and reported with dispersion; a correctness test that sleeps or
   asserts "faster than X" is flaky by construction.
6. **Hardware-dependent criteria are recorded separately.** When a claim needs
   a GPU, the capability stays `partial` until a recorded run on named hardware
   exists. CI passing on a GPU-less machine does not upgrade it.

## Harness

The suite uses a small in-tree harness (`tests/support/test_harness.hpp`)
instead of a third-party framework:

- no network access at configure time, so the build is reproducible offline;
- one binary per module, one CTest case per behaviour via a name filter;
- failures report `file:line` and the expression.

The trade-off is fewer features than GoogleTest or Catch2. For a foundation
with ~15 cases and no fixtures, that is the right trade.

## What is not tested yet, and why

| Area | Reason | Planned |
| --- | --- | --- |
| CUDA/HIP success paths | No such hardware in CI | M3 with a recorded hardware run |
| Vulkan device enumeration | Not implemented | M3 research spike |
| GPU memory accounting | No execution backend | M3 |
| Multi-threaded session use | No concurrent execution API | M2 (with TSan) |
| End-to-end workloads | No execution backend | M1b (CPU), M3 (GPU) |

## Adding a test

1. Pick the behaviour, not the function. Name it `module.behaviour`.
2. Add the case to the right `avant_*_tests` binary.
3. Register the CTest name in `tests/CMakeLists.txt`.
4. If it backs a capability, update the evidence string in
   `core/src/capability.cpp` and the row in `docs/capabilities.md`.
5. Run `ctest --preset debug` and `ctest --preset asan`.
