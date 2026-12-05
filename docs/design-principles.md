# Design principles

These principles are ranked. When two conflict, the lower number wins.

## 1. Technical correctness over completeness

A narrow feature that is true is worth more than a broad feature that is
approximately true. If the correct behaviour is "reject", AvanT rejects.

Consequences in code:

- `DeviceCatalog::add_logical` returns `resource_exhausted` instead of
  accepting a quota that does not fit.
- `Isolation::exclusive` is rejected on devices that only offer
  `shared_sm_percentage`.
- A probe that cannot determine something reports `partial` with a reason,
  rather than filling in a plausible value.

## 2. Explicit resource accounting

Every byte and every unit of compute handed to a caller is charged to a
physical device. Nothing is allocated outside the accounting path, including
temporary buffers.

The test for a new feature is: after it runs, can you reconcile what it used
with what the operating system and driver report? If not, the feature is not
finished.

## 3. Abstraction must not inflate capability

A logical device is a share. An isolation level is a guarantee, not a wish. A
report field describes what was observed, not what would be convenient.

This is why `Maturity` and `Availability` are separate axes: code can be
complete (`implemented`) while the host cannot use it (`unavailable`), and code
can be planned (`proposed`) while the host has the hardware (`available`).

## 4. Hardware and backend independence where practical

The core does not know what a CUDA context is. Vendor types stay inside a
backend. Where independence is impractical — for example, architecture-specific
artifact validation — the exception is documented at the boundary.

"Where practical" is honest: a memory copy between two vendors' devices will
need vendor knowledge somewhere. The goal is to confine it to one adapter, not
to pretend it does not exist.

## 5. Predictable execution

No hidden synchronization, no hidden copies, no hidden retries. A copy happens
because the plan says so. A barrier exists because a dependency requires it.

Predictability also means deterministic reports: same host, same driver, same
output apart from timestamps.

## 6. Measurable performance

A performance claim needs a workload, a device, an isolation level, a
measurement method and a repetition count. Anything less is an anecdote and is
labelled as such.

Modelled numbers are allowed and useful, but they live in a different field
from measured numbers and are never aggregated with them.

## 7. Clear separation between abstraction and physical capability

Three questions, three answers:

- What does the hardware provide? (`PhysicalDevice`, queried)
- What is this workload allowed to use? (`LogicalDevice`, validated)
- What did it actually use? (accounting and telemetry, measured)

Mixing the answers is how projects end up claiming that a scheduling decision
created hardware.

## 8. Long-term maintainability

- No third-party dependency in the core build. The framework must build on a
  clean machine with a compiler, CMake and Ninja.
- One module, one reason to change.
- Public headers are small; implementation details stay in `.cpp` files.
- An architecture decision that is not obvious gets an ADR, not a comment
  buried in code.

## 9. Testability

Every capability claim has a test or a named measurement. Tests run without
special hardware; hardware-dependent paths are written so their absence is a
testable condition. This is why the CUDA probe is tested on a machine without
CUDA: the "unavailable" path is part of the contract.

## 10. Security and isolation when running workloads

Isolation is requested, not assumed. The isolation ladder documents what each
level does and does not guarantee. `physical_partition` is the first level that
provides error isolation on NVIDIA hardware; MPS does not. AvanT must not be
described as a security boundary at levels below `physical_partition` or
`exclusive`.

Untrusted kernels are out of scope until there is a threat model that names
what is being protected and from whom.

## 11. Avoid premature abstraction

The repository deliberately lacks `scheduler/`, `profiler/`, `planner/` and
`memory/` directories. They are designed, not built. Creating an interface
before the second implementation exists tends to produce the wrong interface
with a stable-looking name.

## 12. No fake implementations

A function that returns a constant is not a discovery layer. A struct that is
never populated is not an inventory. A test that asserts nothing is not
evidence.

If a milestone cannot be finished, it is better to ship the smaller true thing
and record the gap in [capabilities.md](capabilities.md).
