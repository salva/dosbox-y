# DOSBox-Y Engineering Guidelines

Read this file when starting or resuming project work, alongside the accepted
task brief and `TODO.md`. These guidelines govern how to deliver the authorized
work; they do not expand its scope or turn historical proposals into requirements.

## Simplicity and architecture

- **KISS:** prefer clear, direct code and the fewest mechanisms that satisfy the
  actual requirements. Correctness and understandable architecture take priority
  over cleverness, generic extensibility or merely minimizing the diff.
- Keep changes as little intrusive as practical. Fix the root cause across the
  relevant owners rather than layering local workarounds; a coherent refactor is
  appropriate when it makes the required change simpler. Do not refactor unrelated
  subsystems or build a framework for hypothetical future users.
- Reuse existing DOSBox-X debugger functionality and primitives, including the
  ncurses debugger integration where practical. Avoid duplicating debugger logic
  unless there is a clear, documented need. Interactive, MCP, RPC and Lua surfaces
  should project shared native operations and ownership, not acquire competing
  execution loops or independent copies of machine state.
- Keep abstractions small and justified by present callers. Thin front-end and
  transport adapters are legitimate; speculative plugin systems, generic engines,
  redundant registries and layers that only forward calls are not goals.
- Prefer one current internal contract and update its producers, consumers, tests
  and docs together. Do not add shims or dual paths merely to avoid updating our
  own callers. Preserve explicitly supported upstream/public behavior; a cleaner
  design is not permission to remove unrelated capabilities or break promised
  interfaces. Remove genuinely dead code, not unfamiliar active paths.

## Scope and decisions

- Deliver the smallest coherent changeset that satisfies the intended outcome
  and leaves the system working. Make necessary cross-cutting fixes fully, but
  defer unrelated cleanup, speculative robustness and broad qualification work.
- An evidenced defect does not automatically justify its proposed remedy.
  Consider simplifying or removing an introduced mechanism before adding more
  machinery to sustain it. Preserve useful work and factual failure evidence.
- Keep advisory/diagnostic behavior owner-local and simple; do not add retry,
  acknowledgement or recovery protocols solely to guarantee its delivery. This
  does not excuse stranded resources, incorrect machine state, unreported effects
  or broken execution ownership.
- Escalate material changes to scope, supported behavior or product guarantees.
  Ordinary implementation and refactoring choices within the agreed requirements
  remain autonomous; do not invent repeated owner-approval gates.
- Follow `TODO.md`'s bounded baseline and design-led rebase sequence. Use the
  reviewed design to resolve semantic conflicts, introducing coherent design
  slices during the rebase where useful; do not blindly take either side or force
  a wholesale redesign into every conflict. Consumer adoption remains separate.

## Correctness and validation

- Reject invalid requests and impossible consumed state at the owning operation
  using its established error/fatal semantics. Do not silently normalize, invent
  successful defaults, replay uncertain effects or pretend a partial operation
  rolled back. Expected unsupported cases should have explicit outcomes.
- Validate external input and real authority/lifetime boundaries where consumed.
  Avoid duplicated preflight sweeps, speculative internal guards and assertions
  for states correct operation cannot produce. Required stop/context, native
  resource and save/load checks are correctness rules, not disposable ceremony.
- Do not complicate production architecture for tests. Prefer a few meaningful
  regression and real consumer-path checks over trivial coverage, brittle source
  matching or mocks that dictate the implementation. Use small helpers only when
  they also clarify production code.
- Validate at coherent build/regression boundaries, not by rerunning every broad
  gate after each tiny edit. Real installed interactive/MCP/Lua and save/restore
  paths matter more than interface existence or isolated helper success. Preserve
  failing checks and explain applicability; do not weaken assertions to get green.
- Keep documentation and capability claims aligned with the exact tested input.
  Static review, an archive being written and historical acceptance are not proof
  of current end-to-end behavior. Commit coherent, validated work promptly.

## Agent handoff

Planners must tell each newly activated or resumed child to read this file, and
include a reference in new task briefs. Carry the current task delta in activation
direction; do not paste this entire policy into every message or assume a parent's
instructions are automatically inherited by grandchildren. Reviewers assess these
guidelines against the actual accepted scope, not as a demand for extra features.
