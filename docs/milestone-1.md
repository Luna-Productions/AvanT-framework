# First milestone: verified inventory and CPU execution baseline

M1 is split in two because discovery and execution have different risks.

- **M1a (complete, in this repository):** accurate inventory of a host and its
  drivers, with quota validation and a report schema.
- **M1b (next):** run real work on the CPU with explicit accounting.

A milestone is accepted only when every criterion below can be checked by
someone other than the author, on a machine that is not the author's laptop.

## M1a acceptance criteria (met)

| # | Criterion | How it is verified |
| --- | --- | --- |
| 1 | Builds with GCC and Clang, Debug and Release, warnings as errors | CI matrix |
| 2 | All tests pass under ASan/UBSan | CI sanitizer job |
| 3 | `avant_probe --json` is valid JSON matching schema v1 | `cli.json_schema` CTest |
| 4 | A host with no NVIDIA or AMD driver reports `unavailable` with a reason and zero devices | `backends.cuda_absent_reports_unavailable`, `backends.hip_absent_reports_unavailable` |
| 5 | A detected device is never reported as executable | `backends.default_set` asserts `execution == proposed` |
| 6 | A quota that exceeds device memory is rejected | `device_catalog.rejects_overcommit` |
| 7 | A quota that requests unsupported isolation is rejected | `device_catalog.isolation_required` |
| 8 | Every `implemented` capability names a reproducible test | `capability.ledger_invariants` |
| 9 | The capability document and the code cannot drift | `capability.docs_in_sync` |
| 10 | Session lifecycle is explicit and idempotent | `session.lifecycle` |

## M1b scope

### Deliverables

1. `compute/cpu/` — worker pool with an explicit worker count, bounded queue,
   and no implicit oversubscription of the host.
2. `memory/` — host memory pool: size classes, alignment guarantees, hard byte
   limit, per-allocation charge and release.
3. `runtime/` — execution of a CPU `OpGraph` with function-pointer artifacts
   (Tier 2) and library-style calls (Tier 1).
4. `examples/` — SAXPY and a reduction, printing accounting before and after.
5. Tests for accounting, limit enforcement, determinism and leak behaviour.

### Acceptance criteria

| # | Criterion | How it is verified |
| --- | --- | --- |
| 1 | A CPU kernel runs on buffers allocated through the pool and produces the expected result | Deterministic SAXPY test against a reference loop |
| 2 | Every allocated byte is charged to the host pool, and total charge returns to zero after teardown | Accounting test + ASan leak check |
| 3 | A pool limit is hard: an allocation beyond it returns `resource_exhausted` and does not crash | Limit test |
| 4 | A plan that needs more workers than the quota allows is rejected, not silently serialized | Scheduler admission test |
| 5 | The same input produces the same output across repeated runs and worker counts | Determinism test over 3 worker counts |
| 6 | Timings are labelled `host_timer` and report dispersion over at least 5 repetitions | Example output check + unit test on the measurement record |
| 7 | No execution path allocates outside the pool | ASan/LSan clean, plus an assertion that pool counters match allocator totals |
| 8 | The capability ledger moves `compute.cpu.execution` and `memory.pooling` to `implemented` with test evidence | `capability.ledger_invariants` |

### Out of scope for M1b

- GPU execution, device memory, transfers.
- Preemption, priorities beyond FIFO, migration.
- Declarative configuration files.
- Performance claims of any kind. M1b measures, it does not compare.

## Definition of done for the milestone

1. All criteria above are checked in CI, except those that need hardware; those
   are checked in a recorded run with the machine named.
2. `docs/capabilities.md` and `core/src/capability.cpp` agree, and the test
   proves it.
3. `docs/architecture.md` describes what was actually built; if the design
   changed, the document changed in the same pull request.
4. A new contributor can build, test and run the example using only
   `docs/build.md`.
