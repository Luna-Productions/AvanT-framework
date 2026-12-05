# Contributing to AvanT

AvanT is maintained by Neko AI. Contributions are welcome once the public
interface stabilises; during 0.1.0 the most useful contribution is a precise
bug report or a correction to the technical documentation.

## Before you start

1. Read [scope.md](docs/scope.md) and [design-principles.md](docs/design-principles.md).
   A change that contradicts them needs a discussion first, not a pull request.
2. Read [capabilities.md](docs/capabilities.md). Claims are the product's
   currency; adding one has rules.
3. For a design change, open an ADR draft under `docs/adr/` before writing code.

## Build and test

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
cmake --preset asan && cmake --build --preset asan && ctest --preset asan
```

See [docs/build.md](docs/build.md) for requirements and troubleshooting.

## What a pull request must contain

- A behaviour change with a test that fails without it.
- Capability ledger and `docs/capabilities.md` updated together.
- Architecture documentation updated if a module boundary changed.
- `clang-format` clean.
- No new third-party dependency without an ADR.

## What will be rejected

- A capability claim without evidence.
- A feature that silently degrades isolation or oversubscribes memory.
- A change that presents a logical device as additional hardware.
- Benchmark numbers without a workload, device, isolation level, method and
  repetition count.
- Reformatted unrelated code.

## Commit messages

State the behaviour change in the imperative mood, then the reason:

```text
Reject compute quotas that oversubscribe a device

The catalog previously accepted fractions that summed above 1.0 for
partitioned devices, which let a plan reserve more compute than the
device exposes. Only time-sliced devices may overlap in time.
```

Every commit is signed off under the DCO:

```bash
git commit -s -m "..."
```

## Reporting a correctness problem

Include the output of `avant_probe --json`, the platform, the driver version,
and the exact command that failed. The report already contains the build
revision and the host inventory, which is usually enough to reproduce a
discovery bug.

## Code of conduct

Be precise, be civil, and argue about the design rather than the author.
Technical disagreement is expected; unsupported claims are not.
