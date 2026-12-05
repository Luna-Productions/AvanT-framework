# ADR-0002: Two-axis capability model with test-enforced evidence

- Status: accepted
- Date: 2026-12-05
- Deciders: Neko AI

## Context

Compute projects routinely claim more than they deliver: "supports multi-GPU",
"virtualizes memory", "runs on any accelerator". Once such a claim is in a
README, users build on it, and the correction costs more than the claim was
worth. AvanT's credibility depends on claims that are cheap to check and hard
to inflate.

Two different questions are usually conflated:

1. How complete is the implementation? (a property of the code)
2. Can it be used on this machine right now? (a property of the host)

A single "supported: yes/no" field cannot express "the code is finished, but
this host has no NVIDIA driver" or "the host has the hardware, but AvanT cannot
execute on it yet".

## Decision

1. **Two independent axes.**
   - `Maturity`: `implemented`, `partial`, `proposed`, `research`,
     `not_feasible` — a property of the code.
   - `Availability`: `available`, `degraded`, `unavailable`, `unknown` — an
     observation of the current host.
2. **A single ledger in code** (`capability_ledger()` in
   `core/src/capability.cpp`) is the source of truth. Each record has an id, a
   one-line summary, a maturity, and evidence.
3. **Evidence is mandatory for `implemented` and `partial`.** Evidence is a
   CTest case name or a named measurement protocol.
4. **Tests enforce the rules.** `capability.ledger_invariants` checks ids are
   unique and evidence is present; `capability.docs_in_sync` checks that every
   id appears in `docs/capabilities.md`.
5. **Reports repeat the non-claims.** Every machine-readable report carries a
   `boundaries` array so a consumer cannot read the inventory as a capacity
   promise.

## Consequences

Positive:

- A claim cannot be added without a test or a recorded measurement.
- Documentation drift fails CI rather than misleading a user.
- Users can distinguish "not built yet" from "not available here".

Negative:

- Every feature change touches three places (code, ledger, document). This is
  deliberate friction.
- Some claims remain `partial` for a long time because CI lacks hardware. That
  is the honest state, not a defect in the model.
- Evidence strings can rot if a test is renamed; the convention is that CTest
  case names are stable identifiers.

## Alternatives considered

| Alternative | Rejected because |
| --- | --- |
| Free-text README table | Not checkable, drifts immediately |
| Single `supported` boolean | Cannot express code-complete versus host-unavailable |
| Generated documentation only | Users read Markdown; a generated page nobody opens does not help |
| Feature flags in code only | Invisible to users and to release notes |

## Follow-up

- Consider a CI check that every `test:<name>` evidence string resolves to a
  registered CTest case (noted in `docs/testing-strategy.md`).
