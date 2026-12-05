# Coding conventions

The goal is code that a new contributor can audit without asking the author
what it means.

## Language

- C++23. Do not use compiler-specific extensions in public headers.
- No RTTI-dependent design, no exceptions on the hot path. Fallible functions
  return `avant::Result<T>` / `avant::Status`.
- Exceptions are caught at the session boundary and converted to `Error`
  values, because vendor libraries throw.

## Formatting

- `.clang-format` is authoritative (Google base, 100 columns, 2-space indent,
  left-aligned pointers).
- `clang-format --dry-run --Werror` runs in CI. Do not reformat unrelated code
  in a functional change.

## Naming

| Entity | Style | Example |
| --- | --- | --- |
| Types, enums | `PascalCase` | `PhysicalDevice`, `Isolation` |
| Functions, variables | `snake_case` | `probe_host`, `max_isolation` |
| Private members | `snake_case_` | `physical_` |
| Constants | `kPascalCase` | `kVersionMajor` |
| Enum values | `snake_case` | `Isolation::shared_sm_percentage` |
| Test cases | dotted string | `"device_catalog.rejects_overcommit"` |

Names describe what a thing is, not how it is implemented. `quota` beats
`size2`. `physical_index` beats `idx`.

## Headers

- Public headers live in `include/avant/`. Include what you use; do not rely on
  transitive includes.
- `#pragma once`.
- No `using namespace` in headers.
- Keep implementation details in `.cpp` files. A header should describe the
  contract, not the algorithm.
- Value types are aggregates with default member initialisers, so a
  zero-initialised instance is valid and obviously so.

## Ownership and lifetime

- No raw `new`/`delete`. Use values, `std::vector`, `std::unique_ptr`.
- A function that allocates states who owns the result, in the header.
- A logical device never outlives its physical device; the catalog enforces the
  reference, the runtime enforces the lifetime.
- No global mutable state. `Session` owns state for its lifetime.

## Error handling

- `Error` carries a code, a human message, and a context string that identifies
  the object involved (`"cuda:0"`, `"slice-a"`).
- Messages state what was attempted and what the constraint was, not just "invalid".
  Good: `quota exceeds remaining device memory; AvanT never oversubscribes memory (cuda:0: requested 17179869184, remaining 8589934592)`.
- Never swallow an error silently. If a probe cannot determine something, the
  result says so and the report carries the reason.
- Do not encode errors in sentinel values (`-1`, empty string, `0`).

## Comments

- Comment the non-obvious: invariants, platform quirks, why a safer approach is
  wrong here, deliberate trade-offs.
- Do not narrate the code, the diff or the history. That belongs in the commit
  message or the ADR.
- Every public declaration gets a short comment stating the contract; every
  invariant that is enforced in code gets a comment naming the consequence of
  violating it.

## Capability claims

Any user-visible behaviour change requires an entry in
`core/src/capability.cpp` and `docs/capabilities.md`:

- new behaviour that works and is tested: `implemented` with `test:<name>`;
- behaviour that works only on some hardware or platforms: `partial` with the
  gap named;
- behaviour that is designed but absent: `proposed`;
- behaviour that needs a decision or a study: `research`;
- behaviour that is impossible or permanently out of scope: `not_feasible`.

`implemented` without a test fails `capability.ledger_invariants`. A capability
id missing from the document fails `capability.docs_in_sync`.

## Tests

- One behaviour per test case; the name says what is true, not what is run
  (`device_catalog.rejects_overcommit`, not `test_add_logical`).
- Prefer real code paths. Do not mock the host, the filesystem or the dynamic
  loader; the absence of a driver is itself a contract worth testing.
- A hardware-dependent assertion is written so that the absence of hardware
  produces a meaningful check, not a silent pass.
- A test that cannot fail is not a test.

## Dependencies

- No new runtime dependency in the core build without an ADR. The core must
  build offline with a compiler, CMake and Ninja.
- Development-only tools are acceptable if pinned and optional.

## Commits and pull requests

- One logical change per commit; the message states the behaviour change.
- A pull request that changes a capability must change the ledger, the document
  and the test in the same change.
- If a design decision is not obvious, add an ADR rather than a long comment.
