# PM debugger use cases

Consumer intake, 2026-11-11. These use cases describe what the PowerMonger
reconstruction project needs to observe in its selected local DOS reference.
They are **not a debugger design, implementation plan, or request to adopt a new
toolchain**. DOSBox-Y should determine the simplest suitable route: existing
debugger operations, Lua orchestration, targeted native observations, or another
solution. A GDB-shaped API and general access to emulator internals are not goals.

## Context and evidence limits

PM must explain original simulation/control behavior and compare consequential
state transitions with its reconstructed simulator. Observation must not modify
guest code, data or registers to manufacture the behavior being investigated.
Natural keyboard/mouse input is distinct from debugger state mutation.

PM currently uses a fixed October 20 read-only DOSBox-Y installation, executable
SHA256 `5e06cd9c68cc5bb2d3d95ba4c0229abbd726ec6eddb0a9975db479aa950e96f9`.
Its GDB controller launches its own emulator process; it does not attach to an
unrelated running instance. The historical switch from Lua followed a timeout
after resume during DOS `EXEC`. That was a particular integration failure, not
proof that Lua cannot support these use cases.

The capability comments below come from static inspection of DOSBox-Y source
commit `5c3d2a00f395bbcec38175605cda8128604dc090`, in the independent
`original-savestate-restart/` repository. They do not certify that PM's installed
snapshot, a newer binary, or a complete PM Lua workflow provides those behaviors.
The new maintenance-event GDB implementation was not live-qualified by this
comparison. Historical scripts show actual consumer techniques, not universal
correctness or fidelity acceptance.

## UC1 — Inspect a coherent stopped guest state

**Purpose.** Identify the current actor, selected object, instruction context and
simulation values without inferring state from screenshots alone. For example,
read an actor's food, counters and record fields before a maintenance operation.

**Required result.** Read bounded guest memory ranges and relevant registers,
segments and flags from one stopped state. Address interpretation must be clear;
an invalid address or unavailable value must not silently become zero. Associate
the snapshot with the actual session and stop. Reading must not advance execution.

**Current GDB technique.** `OwnedDebugger.evaluate()` reads expressions involving
`cpu_regs` and `Segs`; memory reads use host addresses derived from `MemBase`.
Witness scripts combine these into bounded snapshots.

**DOSBox-Y analysis.** Guest register/flag and memory reads already exist in Lua.
PM does not inherently need the C++ layout or `MemBase` expression route. Qualify
address resolution and stopped-state coherence on the actual chosen installation.

## UC2 — Stop at a precisely described guest instruction boundary

**Purpose.** Observe the operands before an instruction changes state, then reach
a later meaningful boundary to observe its consequence. Distinguish a routine
being reached from its effects having happened.

**Required result.** Stop at a specified guest code location, with enough context
to distinguish aliases or the wrong actor. Report whether the instruction there
has yet executed. Continuing to a successor boundary must be explicit. A timeout,
unrelated stop or missed target must not be reported as successful execution.

**Current GDB technique.** The maintenance witness breaks on the emulator's
`DEBUG_HeavyIsBreakpoint` pre-instruction hook and filters guest CS/IP and other
registers. Other historical scripts watch host reads of guest code bytes and
filter guest CS/IP; those are a different observation technique.

**DOSBox-Y analysis.** Guest execution breakpoints exist. They appear suitable
for the intended pre-instruction observations, subject to qualification of exact
stop/resume behavior and relevant CPU mode. A host code-byte read is not itself
proof of guest instruction entry, execution or retirement; replacing that
workaround should preserve the intended guest fact, not its accidental mechanism.

## UC3 — Follow one bounded event through conditional, related stops

**Purpose.** Connect causes and effects for one actor despite repeated routine
entries, alternative branches and helper calls. A single unconditional breakpoint
or two unrelated snapshots cannot establish that relationship.

**Concrete PM example.** The maintenance investigation follows a guest event from
`74D1` to its corresponding `6B89`, including a branch-dependent `74E3` cut and
helper boundaries. The current driver names nine cuts: entry, helpers,
debit-before, debit-after, planner-before, planner-after, terrain, tail and exit.
These offsets are campaign-specific evidence, not fixed DOSBox-Y requirements.
The purpose is to distinguish food credit, maintenance/payment and subsequent
production-related behavior rather than merely collect another state dump.

**Required result.** Retain a small observation state across stops; select the
relevant actor/context; record bounded snapshots; and associate later cuts with
the same invocation using relevant actor and stack/return context. Handle valid
branch alternatives explicitly. Bound elapsed time, hits and bytes read. Report
partial progress, overflow, context mismatch and observation failure without
inventing a completed event or interpreting missing evidence as guest rejection.

**Current GDB technique.** `gdb_witness.install_maintenance()` maintains a Python
state machine around the pre-instruction hook. `maintenance_event.py` validates
finite targets/read ranges. Historical deferred witnesses rotate a small set of
watchpoints and retain selection/copy/application state across stops.

**DOSBox-Y analysis.** Stateful sequencing is not intrinsically GDB-specific.
Persistent Lua state and ordinary guest breakpoints may suffice. Lua predicates
and callbacks also exist in the inspected source, but are gated behind
`DOSBOX_Y_EXPERIMENTAL_PREDICATE_GATE_G`; their existence is not production
qualification. Decide whether ordinary stopped-script sequencing already meets
the need before adding callback machinery or a new observation framework.

## UC4 — Identify reads and accesses, including unchanged-value writes

**Purpose.** Determine whether a field was consulted, which operation touched it,
and whether a reused object/slot was written even when its final bytes stayed the
same. This matters for identity/lifetime and selection-to-output investigations.

**Required result.** Where the investigation needs access evidence, distinguish
read, write and value-change observations. A same-value write must not disappear
merely because before/after snapshots match. Identify the observed range and
execution context, and state the observation boundary. If access coverage is
limited, explain that limit; absence of a hit is not proof of no access unless
the relevant execution and access paths were covered.

**Current GDB technique.** Historical witnesses use `gdb.WP_READ`, `WP_WRITE` and
`WP_ACCESS` on host memory backing guest bytes. Identity observations combine
fixed field-write watches with rotating code-byte read watches. Access watches
can expose writes that do not change values; exact GDB watchpoint behavior and
host hardware limits still matter. A normal value-change write watch alone must
not be assumed to provide this guarantee.

**DOSBox-Y analysis.** No direct corresponding read/access-watch API was found
in the inspected Lua bindings. Native `BPM`/`BPLM` memory-change breakpoints are
not equivalent: reads and same-value writes need not change memory. An execution
breakpoint at a known consumer can answer a narrower question, but is not a
general substitute when the unknown is which operation accesses the field.

Crucially, existing GDB watches observe **host accesses** to backing memory.
Instruction fetching, emulator bookkeeping or debugger reads can differ from
guest data accesses. DOSBox-Y may offer a better guest-semantic observation route;
define whether each use case needs guest access evidence, host access diagnosis,
or both, rather than blindly reproducing host hardware-watchpoint behavior.

## UC5 — Diagnose an emulator observation/addressing problem

**Purpose.** Explain why a requested guest observation cannot be trusted: for
example, whether a read used the expected backing memory or whether a stop was
an emulator-side event rather than the intended guest boundary.

**Required result.** Obtain enough diagnostic context to distinguish a guest
finding from a debugger/emulator limitation or failure. The normal gameplay
consumer needs a trustworthy guest result or an explicit unsupported/error
outcome, not unrestricted visibility into every C++ object.

**Current GDB technique.** Expressions inspect symbols such as `MemBase`,
`cpu_regs`, `Segs`, `PIC_Ticks` and, in historical investigations, paging internals.
Native function breakpoints expose emulator execution locations. These are
capabilities of a host debugger beyond ordinary guest-state inspection.

**DOSBox-Y analysis.** No general Lua equivalent for arbitrary C++ expressions
was found. Some uses are merely implementation details of UC1/UC2 and disappear
with a reliable guest API. Other emulator diagnosis may reasonably remain an
external-debugger task or use a narrow diagnostic. Do not turn the current GDB
expression vocabulary into a requirement to expose arbitrary host internals.
Likewise, a host tick value is not automatically a guest instruction count.

## UC6 — Keep one controlled session across observation steps

**Purpose.** Let successive research tool calls inspect, continue and capture the
same naturally reached game state without restarting the game, losing identity,
or accidentally sending input twice after a timeout.

**Required result.** Preserve one session and observer state across caller
processes. Make stopped/running/completed/error state distinguishable. Use finite
operation/session limits and retain partial observations. On uncertain execution
or input outcome, do not silently replay it or claim rollback. The owner must be
able to end the session and clean up its own resources without affecting others.

**Current GDB technique.** `natural_session.py` keeps an owned GDB/MI process and
emulator under a finite systemd-managed session. A private socket lets successive
tool processes reach that owner. External X input/screenshots provide interaction
and visual evidence; logs bind requests, stops and process identity.

**DOSBox-Y analysis.** Managed persistent Lua sessions exist; see
`original-savestate-restart/docs/managed-lua-session.md` at the cited revision.
Their installation, FD3 transport and PM integration must be checked on the
chosen package. Persistence, screenshots, input ownership and process cleanup
are not uniquely GDB features. This use case does not require copying PM's socket
or systemd architecture into DOSBox-Y, nor supporting concurrent controllers.

## Focused evaluation, not a new qualification program

For a proposed route, first select the actual consumer question. A small
instruction-boundary and before/after witness can establish UC1–UC3 applicability;
a controlled read and unchanged-value write can distinguish UC4 access semantics
from value-change detection. Check UC6 across actual successive caller processes
only if that is the proposed integration. Preserve failures and partial evidence.

API presence, source inspection and offline GDB syntax checks are not runtime
proof. Conversely, one historical Lua timeout does not justify assuming a general
capability gap. No full emulator rebuild/test sweep, PM toolchain adoption, live
session interruption, new controller protocol or GDB removal is requested here.

## Consumer and implementation references

Paths below are relative to the workspace sibling `../pm/`; they document PM's
current mechanisms and may evolve independently of this intake:

- `tools/ops/NATURAL-SESSION.md`: fallback rationale and persistent-session rules.
- `tools/ops/natural_session.py`: current session owner, input/capture and requests.
- `tools/managed-session/gdb_rcp.py`: owned GDB/MI transport and host-state reads.
- `tools/managed-session/gdb_witness.py` and `maintenance_event.py`: bounded
  maintenance-event observation and its finite configuration.
- `tools/managed-session/identity_witness.py`: identity/lifetime access evidence.
- `tools/managed-session/deferred_witness.py`: conditional multi-stop sequencing.
- `tools/managed-session/feedback_witness.py`: selection-to-output code-byte watches.

DOSBox-Y source evidence at the cited commit: `src/debug/debug_lua.cpp`,
`src/debug/debug_common.h`, `src/debug/debug.cpp` and
`docs/managed-lua-session.md` in the independent source repository. No original
game assets or captured guest-memory dumps are included in this document.
