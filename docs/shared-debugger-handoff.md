# Shared debugger traces, implementation and rebase handoff

Adaptable exclusive-session design candidate, 2026-10-21; independent review remains required. All proposed traces are **examples, not executed transcripts**. Use [design](shared-debugger-design.md) and [source map](shared-debugger-sources.md). The [input manifest](shared-debugger-inputs.txt) is historical upstream provenance, not the current working/build input.

## Current direction and source delta

Exactly one debugger session/frontend may attach; second attachment is refused until full detach/cleanup. Interactive Lua is scripting within that selected session. There is no observer attachment, control-transfer protocol, multi-client resource catalogue or later concurrency objective. Shared native code is exercised sequentially. This direction supersedes the historical claim/transfer implementation notes below; those notes are retained as provenance, not acceptance criteria or instructions to finish removed mechanisms.

Fresh implementation now uses one direct attachment at the native owner; transferable Claim and fallback APIs are removed. Bridge EXEC carries its exact connection attachment into the parser. F9, common register/breakpoint effects and Agent memory/trace effects check selected-session/resource admission. Standalone Lua remains synchronous at startup without fabricating a machine invocation; its queued intent still requires real invocation/checkpoint ancestry. Public RUN has no prototype one-second ceiling; explicitly bounded/log requests retain limits. Ordinary `DETACH` closes admission and retires session breakpoints, parser search/symbol/history/input and heavy instrumentation only after operation unwind and after live state/evaluator borrowers permit disposal. Persistent/managed Lua has its own disposal path and cannot be cleared by ordinary detach. These first-slice changes are accepted at commit `5e4bfb4806d460d6f5e0c89eddf72d29ab1a1774` (tree `9ca9afb41ab6043721703b5551eb5bfa054bde93`), independently assessed by card-c-b; they are not author-uncommitted work. The bounded RPC follow-on supplies the following scoped implementation (exact commit/tree receipt in [[card:card-c-d]] status): terminal categories are projected synchronously after cleanup/before native result release; operations retain selected native IDs and terminal wait snapshots. Selected DOS PSP plus machine-owner termination is latched, excluding TSR and foreign/nested PSP, and target absence is published only after shell return and native detach. Eligible launch is deferred out of nested keyboard/idle callbacks; first-shell CON polling supplies the existing root machine boundary without reclassifying callback ancestry. POSIX's selected `unix_socket` path now has a private-directory serial transport rather than the prior unavailable stub. Real RPC tests exercise natural exit, subsequent target, terminate and nested child return with a live selected parent. These are author evidence, not independent selected-candidate acceptance. An extracted HEAD-plus-bounded-files candidate builds with heavy debug/Lua/SDL2/agent (config SHA256 `765e17e9d13918f61f27058ed933752d09d56539e4131f4bbf83a51c7b84a26b`); final production binary SHA256 `824bfb07651531259080fb2501701d8b7331d13671efe0e96caf1bbc972da03b`. Actual assertion-bearing RPC runtime in `proc-23f22d99cab5` covers entry/into/breakpoint/over, immutable wait/retry, natural exit/reuse/terminate, nested child return, running socket reconnect/no replay, pause and resident uncertainty. Native dispatcher seam `proc-1c1cacee8444` covers cleanup-before-projection for log-open, exception (rethrow), negative decoder, Pending/Active attachment loss, continuation loss and owner departure; it is not real RPC fault injection. Earlier `proc-54556f18a3c0` also passed runtime/native/Unix transport/queue/unlaunched-stop checks; no production transport/queue changes since. Fixtures preserve failed setup/assertion runs; passing seams do not certify all runtime error or platform paths. POSIX transport is needed by the selected public `unix_socket` configuration, not a parallel execution controller. Socket loss retains the session and uncertainty; reconnect reads/cached retry do not replay execution. Parent retains focused nonauthor exact-input assessment and the entire other priority3 scope.

The native continuing grant, exact invocation cleanup, connection generation, operation-owned log/temporary breakpoint cleanup and held PIC fixes are retained. The direct finalization route is cleanup/unwind → native terminal fact → selected adapter consumption/projection → result release, including continuing RPC results and error/exit paths. Result release alone does not detach. The bounded interactive/bridge slice does not certify all RPC terminal/lifecycle paths or later state joins.

## Current implementation receipt

See [exclusive native slice](exclusive-native-slice.md) for the selected semantic
closure, supported routes, author-validation boundary and remaining parent scope.
Parser ingress now supplies the exact attachment; neither parser context lookup
nor native resume manufactures frontend authority. Interactive and existing bridge
runtime checks cover separate use plus detach/reuse, foreign F9/raw rejection,
continuous RUN/BREAK and actual Active socket loss. Detailed exact-input receipts
are maintained in the delivering card status; historical paragraphs below do not
supersede this implementation or certify later managed-Lua/RPC/state paths.

## Historical working-source notes (pre-exclusive-design correction)

The following observations were authored during integration and may describe different working revisions. In particular, claims, frontend arrays, transfer tests and the later paragraph saying resume leaves the finite slot are historical implementation details, not current design requirements. No historical fixture/build report becomes real consumer qualification through this edit.

The same native slot now carries decoder-entry, virtual-millisecond and monotonic
wall-millisecond ceilings (defaults 100000/1000/1000), sampled after its initial
decoder/callback suffix and before subsequent normal/watch-loop turns. Expiry
requests the common held stop; cleanup and immutable terminal publication still
wait for the return seam. Lua terminal observations expose `budget_exhausted`.
Observed expiry is latched until terminal retirement; a later clock sample cannot
renew an unwinding grant. Bridge RUN/INT/LOG admission replies remain immediate,
while the existing event channel emits `execution_terminal` after exact result
retirement with operation, failure, budget flag, decoder entries and copied CS:IP.
This event is optional diagnostic delivery, not a retry/acknowledgement protocol;
a failed send is never replayed on reconnect. STEPIN still replies only after
execution. These projections are not instruction-retirement evidence.
A single decoder/callback turn is not preemptible: overrun is observed afterwards.
These scheduling ceilings do **not** establish retired-instruction accounting,
event arbitration, complete freeze or independent acceptance. They also mean a
continuing resume is finite, not an unbounded background grant; adapters still
need their final public result/continuation presentation review.

Bridge connections now attach using their nonreused transport connection serial;
reconnect cannot acquire that frontend slot before exact old-attachment teardown.
STEPIN and resume carry that attachment and an explicitly acquired native claim
through admission; result reads, release and departure use the exact attachment
rather than looking up whichever Bridge attachment is current. Claim acquisition
requires the classified held checkpoint and refuses continuation poison/state-lease
conflicts. Refused admission releases only its newly acquired claim; an existing
claim is not silently adopted or dropped. Local legacy callers still use
frontend-keyed acquisition. This is a bounded
connection-lifetime migration, not completion of exact-F evaluator/instrumentation
cleanup, typed EXEC mutations, target-generation identity or full R1/R2 validation.

The uncommitted RunMachine-return dispatcher activates parser INT/INTT interrupt
delivery after ingress unwinds. INTT remains held with zero decoder entries; INT
installs its return breakpoint and resumes under that same continuing grant.
Resume/watch/VRT admission likewise leaves held projection, retrace flag, UI and
loop selection unchanged while Pending; their setup now occurs at activation.
The native fixture checks zero interrupt/decoder work before activation and INT
retention until explicit stop. Bridge INT/INTT use the existing interrupt
expression parser and the
exact connection's claim/result lifecycle and existing debugger expression parser;
malformed or unadmitted requests do
not enter the interactive parser. Ordinary EXEC edits/observations still do, so
this is not typed bridge edit/observation acceptance. The bridge fixture also
counts expression reads: a refused claim performs none, and malformed input
releases the acquired claim before returning. Heavy-debug LOG/LOGS/LOGL/LOGC now
queue the same resume request, carrying format/count; file creation and logging
setup occur only at post-ingress activation. Failed open settles without decoder
entry or resume. Extracted native checks cover deferred file/projection effects,
failed open and early held-stop file closure. Dispatcher terminal/exception cleanup
closes its owned log through one request-owned cleanup primitive, including
continuation denial and exact invocation departure (foreign departure leaves it
intact); full instrumentation/attachment cleanup remains open. Bridge LOG variants
now acquire the exact connection claim before reading the shared hexadecimal
count expression, enqueue Bridge-owned execution/instrumentation and retain their
terminal through the existing resume completion path; no Interactive parser
fallback for logging.

The uncommitted RunMachine-return dispatcher retains resume/watch and actual
StepOver run-to requests Active across normal-loop turns, counting decoder entries
at the shared `DOSBOX_DispatchDecoder` boundary. Held DEBUG_Loop returns to that
seam before ingress/UI work so an observed stop settles the grant before a new
command. Predicate suppression is a single-instruction suffix, not a continuing
resume grant. Exceptions settle failure and restore held projection; they do not
prove rollback. Bridge Active polling admits BREAK/PING only and explicitly
refuses EXEC effects. RPC `execution.pause` is classified stop-only on the existing
emulation queue, retaining lifecycle-generation guarding; Active permits that
callback but defers ordinary effects without reordering those effects around the
stop, while Pending pumps neither. Explicit native request claims are validated
as supplied, not silently replaced with a frontend's auto-acquired claim; legacy
claimless callers still use provisional facade acquisition. This repairs
first-slice release without a parallel loop. Losing continuation after subsequent
slices retains recorded decoder-entry accounting rather than replacing it with
zero; no retired-instruction or rollback guarantee is inferred.

The dispatcher also refuses recursive entry while its decoder/callback tail is on
the stack. After that initial frame returns, an Active continuing grant is still
settled only at its exact machine invocation's return seam: a nested invocation
observing held projection cannot clean up or publish its ancestor's terminal.
The extracted fixture checks both on-stack recursion and this post-frame foreign
invocation boundary. Exact claim validation also compares the invocation field
on enqueue and release, not merely attachment/serial. These are narrow owner
boundary checks, not proof that every legacy execution path is nonrecursive.
Active attachment departure now
publishes the shared held native stop only for the exact admitted attachment, without the
interactive tty gate or run-on-entry/toggle policy. Active BREAK/RPC pause also
use that held-stop primitive through DEBUG_EnableDebugger (after predicate/live
stop hooks), not the interactive toggle;
it still refuses detach until settlement after unwind. Exact Active attachment
loss now latches failure in the shared slot before requesting hold; later ordinary
held-stop settlement cannot turn departure into success. The native fixture checks
foreign departure leaves execution alone, matching departure settles failed without
another decoder entry, and request-owned heavy-log instrumentation closes before
that failed terminal is exposed and the slot retires. Over and INT now retain only
the exact internal temporary-breakpoint ID created for the active operation;
shared terminal/exception/departure cleanup clears that ID, not a visible breakpoint
reused by Over. The extracted INT fixture checks the ID survives while Active and
is cleared before terminal/result release; Over disassembly remains doubled there.
Full evaluator/instrument
cleanup and a real Active socket-loss witness remain unqualified.

The native/bridge/held-loop fixtures use extracted production seams and doubles,
not a real shared-owner emulator vertical. Exact attachment identity, cooperative
active-loss cleanup, R1/R2, typed bridge nonexecution operations, common/Lua
synchronous migration, observation/state joins and committed-input acceptance
remain unfinished. No claim of complete F1 or priority-3 acceptance follows.
Standalone Lua evaluation now denies synchronous step/run/live throughout the
evaluation, including before the first intent; intent commits only after close.
Its scripting surface now retains an explicit attachment across ephemeral
lua_State evaluations. request_step acquires an exact claim before recording the
intent; evaluator errors or refused post-close admission release that provisional
claim. Result reads/releases use the retained attachment, not a Frontend lookup.
The real-Lua extraction fixture covers failed evaluation, finalizer denial,
post-close admission refusal followed by successful re-admission, retained result
and explicit release. This is not a persistent interactive-Lua implementation or
an exact attachment departure/teardown qualification. The core's fixed Frontend
attachment arrays and legacy facade auto-acquisition still require migration.

## Representative traces

### A. Sequential exclusive use and interactive scripting

1. Interactive attaches to a legitimately held native target. A second adapter's attach is refused; it receives no registers, snapshots or stop subscriptions. It cannot mutate through raw EXEC, common setters or breakpoint methods.
2. Interactive STEPIN queues one native operation. Command/service frames return, existing decoder/callback primitives execute, cleanup/unwind completes and the UI consumes the native terminal result. Requested cycle budget and measured decoder entries are not advertised as instruction retirement.
3. After result consumption/release, interactive remains the sole session. Lua expression/file evaluation, when implemented at the held service entry, uses that session directly. An execution intent commits only after successful evaluation/conversion/required close unwind; it activates after service return. A later explicit command reads/releases its terminal result. No UI-to-Lua transfer exists.
4. Interactive explicitly detaches; native teardown closes its context, instrumentation, jobs/results and resource use before clearing the attachment. Only then may one existing external adapter attach independently and exercise the same step/hold path. No prior result, Lua global or breakpoint handle is adopted. Each session inspects its own native results; this is not a cross-client shared-stop demonstration.

### B. Breakpoint, stepping and race ordering

1. The sole session owns user breakpoints; StepOver records the exact temporary breakpoint it actually creates. A native hit publishes one stop, preserves actual hit facts and cleans that operation's temporary only, not a reused user breakpoint.
2. After native terminal publication, cancel/poll returns the unchanged result. A later wall sample cannot overwrite the reason. Native exit cleans target instrumentation/trace and settles work before the selected adapter projects exit. A dropped diagnostic event does not strand completion or require guest work to poll it.

### C. Failure, disconnect and uncertain effects

1. Selected RPC accepts work but loses its admission reply. Work can already have effects. Its same live connection/request fingerprint may recover cached results; never automatically replay uncertain work.
2. On disconnect, close admission and revoke known pending work before activation; active work stops cooperatively and settles after unwind with actual effects. Cleanup removes the exact resources and retires terminal slots. Reconnect/another adapter is refused until full teardown, then receives a fresh session with no adoption rights.
3. If native continuation/cleanup cannot settle, retain poison/unsafe fencing and dispose the exact owned target/process, not unrelated endpoints. Transport timeout alone is not exit. Preserve legacy synchronous unsupported-callback poison; a new attachment cannot clear it.

### C2. Terminal before disconnect — state capacity reuse

1. A save terminates: writer/cursor/FD cleanup and lease release complete, publication/durability facts remain in the sole retained state slot. A further state admission by that session waits for explicit release; terminal is not released.
2. Disconnect without release triggers native cleanup of already-terminal as well as teardown-settled records and the retained job/slot. No departed Lua call, acknowledgement or reconnect is required. Copied host diagnostics own no slot/resources.
3. Only after full detach may a fresh session attach and request another state operation under its own actual readiness/lease. It cannot adopt the old result. Unsafe cleanup or entered-install poison forbids reuse. Check these resource cases when the state integration slice reaches them; archive qualification is not a prerequisite to ordinary attachment.

### D. Frozen save and fresh load

1. The selected session's valid held context is necessary but not sufficient. Strict state readiness/lease still requires the established native owner, instrumentation/input and archive checks. No hidden run-to-ready.
2. State save admission O5 acquires exact lease; Lua/evaluator returns. Same-turn job cannot advance. Later classified service entry samples O5/lease generation; Lua returns and LeanAdvance advances one native stage inside that service. CPU/PIC execution remains forbidden. Full output buffer does not prevent finite cleanup or grant guest work.
3. Cancellation before publication cleans owned temporary resources and reports actual cleanup. Cancellation after publication returns published/possibly durability-unknown facts, not rollback. Owner loss during install poisons; it is not unchanged-guest success.
4. Source exits. Different process I2 reaches eligible natural destination, obtains its own H/E, admits strict load under original freshness reservation. Wrong profile/missing owner fails before install with guest unchanged. First installer consumes reservation; partial failure disposes destination.
5. Success invalidates old native handles/checkpoint/lease and stays frozen. Host context globals are not source globals. Immediate restored registers/RAM/manifest inspection executes zero guest work; explicit execution admission under the new context is required. Clipboard guest cache is empty, host clipboard untouched; no replay. This is future qualification, not historical MCP evidence.

### E. Timer and unsafe-context boundary

1. Legacy bridge batch BREAK+LOADSTATE arrives during TIMER_AddTick handler traversal. BREAK may change stopped flags; LOAD still rejects TIMER_InTickHandlers. New adapter enqueues state intent and waits for an independently eligible service, never calls load on this stack.
2. Guest grant reaches a nested Unclassified stop with pending native CS/IP suffix. Publish HeldUnsafe and retained snapshot. Ordinary Lua/read/state operations reject unsafe_context, no fabricated parent E. If exact native continuation lineage is supported, explicit owner continuation consumes H once; otherwise dispose/reject continuation. No implicit finishing suffix just to save.
3. Native target termination fails validated PSP-chain/unwind checks: Poisoned/restart-required, no next target start. Natural exit notification is accepted only for matching I/S/generation and native truth, not a stale queued session callback.

### F. Evaluation intent failures

A script prepares run intent then raises error, returns unsupported values or exceeds bounded encoding: abort intent with zero guest execution and settle any exact provisional resources. Earlier Lua/register edits remain. Successful evaluation commits intent after unwind; lost response after that is uncertain real execution, not retry permission. Previously committed state O is not cancelled by an unrelated bad status script. Nested `luafile`, `serve`, synchronous `dbg.step` or recursive front-end calls reject in managed contexts.

## Delivery sequence (future work, not all-first-slice requirements)

| Phase | Coherent delivery and focused checks | Exit evidence |
|---|---|---|
| 0: draft review | Review this exact document candidate; sole writer reconciles moving source and dependency closure | Review findings and revisions tied to hashes; no static approval implies runtime acceptance |
| 1: first usable exclusive slice | Interactive step/hold plus ONE actual existing adapter, separately/sequentially, on one direct native operation/result path. Refuse second attachment and competing raw effects; correct terminal delivery and preserve existing RUN/STEPIN/terminate/standalone Lua | Complete buildable candidate identity/configuration/executable hash; real ingress → unwind → effect → terminal → caller evidence; meaningful negative attachment/edit checks and cleanup; clean usable semantic commit of that exact validated input |
| 2: remaining callers and lifetime joins | Migrate remaining existing adapters in coherent slices; real held-service managed Lua evaluation/result route, common observations/instrumentation and truthful target exit/termination | Real selected-caller checks, stale connection/loss/terminal-before-loss, actual callback boundary; no all-four-at-once gate and no concurrency feature |
| 3: required frontend features | Interactive expression/file/context UX; selected standard MCP packaging/client and optional trusted Lua policy | Real installed client initialize/discover/useful calls, actual interactive Lua, bounded output/errors and cleanup, exercised exclusively |
| 4: frozen state integration | Complete current-callers' state admission/progress/result extraction around existing archive pipeline; preserve distinct legacy .sav | Exact service/lease/resource order, no-poll cleanup, preinstall negatives versus entered-install poison, publication truth; focused regressions |
| 5: installed supported qualification | Selected real deployments and state profiles, broader save/store work only in its agreed scope | Exact binary/module/client/profile/launch evidence, immediate frozen restore equality and explicit continuation where supported; no cross-client demonstration |

Each slice carries necessary source/tests/docs and honest failure scope. The first deliverable is not all four APIs, full hardware freeze, codec overhaul, persistent Lua or standard MCP packaging. Existing supported behavior cannot be regressed under a “later” label: combine inseparable fixes. A selected diagnostic test profile does not reduce supported hardware/audio. Archive readiness does not gate diagnostic attachment. Noncooperative native callbacks do not justify a universal continuation rewrite or fictitious hard in-process timeout.

Before implementing finite public RUN, resolve the observable continuous-versus-terminal-budget policy in design §3. The current one-second default is not merely a scheduling quantum. Preserve existing behavior pending that choice. The managed Lua route is interactive ingress → existing classified service evaluation → complete unwind → outer dispatch → later explicit result read/release; pre-RunMachine standalone diagnostics remain a separate supported route. If another adapter is selected for the first witness, fix the existing standalone regression but do not require persistent Lua implementation first.

## Historical integration status; current commit discipline

Priority 3 is foundation-led net-delta integration, not a legacy-controller merge
with an optional later architecture decision. The five-stage project sequence is:
bounded baseline; independently reviewed design; foundation-led integration and
migration; remaining front-end/MCP/interactive-Lua features and installed
qualification on that foundation; separately agreed save/store work. The phased
technical checklist above decomposes implementation, not those project priorities.

The following implementation paragraphs are retained historical observations, superseded where the current source-delta section differs; they are not current claim-transfer/observer requirements. The integration branch preserves both upstream and Y reconciliation inputs.
An uncommitted finite-execution prototype now replaces the provisional pending
callback/predicate suffix with `NativeDebug::Execution` and
`DEBUG_DispatchNativeExecution` at the existing RunMachine return seam. Interactive
F11/F10/F5/numeric and RUN/RUNWATCH/STEPIN, Agent step and bridge STEPIN enqueue
rather than execute on their command stack. The held manual debugger toggle also
uses native resume admission instead of directly switching to the normal loop;
the extracted handler branch fixture covers accepted and Busy zero-decoder paths.
The general held DEBUG_Loop turn no longer calls PIC_runIRQs or manufactures a
normal-loop continuation after CS:IP changes. Pending IRQs wait for explicit
execution; a host-event admission returns before more keyboard work. The whole
extracted loop fixture `tests/stopped-continuation/held-loop.py` checks these
boundaries with host/UI doubles, including poison and transport admission; it is
not a real emulator/no-recursion or IRQ delivery qualification.
The slot carries checkpoint,
attachment/claim and copied terminal data; the bridge defers its STEPIN reply.
Native terminal result ownership is independent of the current control claim:
terminal Release/Claim transfer retains the result and capacity reservation;
only its admitting attachment can release it. The native fixture covers transfer,
foreign release refusal and preservation of the new claim after old-result release.
Claims now retain the native invocation at acquisition; enqueue rejects a retained
claim in another invocation even if the request supplies a fresh expected context
or forges its copied claim invocation. Explicit release remains possible. A fresh
checkpoint in the same invocation does not silently discard the controller's claim.
This is one effect-boundary stale-authority check, not complete I/S/G/H identity.
The facade still uses implicit frontend claims; exact per-attachment explicit
claim/teardown migration is not complete. No full R1/R2 acceptance is claimed.
The Agent emulation queue now stops at admission, including repumps while a
native request is pending or active, so a second queued command cannot execute on the
old stopped checkpoint before the outer activation seam. A real queue fixture
(with pending/active state doubled) covers FIFO retention and the existing
multithreaded/delayed/shutdown queue self-test; this is not RPC execution proof.
Standalone Lua files additionally expose `dbg.request_step(cycle_budget)`,
`dbg.execution_result()` and `dbg.release_execution(operation)`: one provisional
intent commits only after successful file evaluation and `lua_close` return;
failure drops it with zero requested execution. This is not the final per-F
reusable Lua facility: legacy synchronous step/run/phase paths remain, and the
new file-local intent does not migrate live automation or provide request_run.

These are implementation inputs, **not qualified foundation delivery**. Frontend
enum attachments are not exact transport-connection F identities. Resume still
leaves the finite slot for the ordinary loop; explicit continuing grant, actual
retirement/event accounting, observer stop arbitration, exact teardown/claim
transfer and complete observation/instrumentation/state joins remain unfinished.
Non-bridge/non-Lua results currently auto-release. The normal-loop and debugger
now share `DOSBOX_DispatchDecoder` and `DOSBOX_DispatchCallback`: decoder
page-fault policy and optional slice-observer notifications are paired through
return/exception unwind, and callback identity/policy are restored on unwind.
This fixes the debugger's missing observer/policy boundary, not recursive
execution or retired-instruction accounting. Exact slot detach now retires
an unactivated pending request without entering its decoder and releases its
slot/claim after caller-owned resource unwind; active detach remains refused.
This primitive is not transport teardown orchestration or R1 qualification.
`debug_common.cpp` still calls
DEBUG_Run synchronously; DEBUG_Wait still recursively enters RunMachine. Pending
checks alone therefore prove neither no bypass/no recursion nor R1/R2. No real
shared-owner runtime vertical, committed integration or independent implementation
acceptance is claimed. Do not advertise the prototype as the reviewed framework.

Commits must express coherent semantic purposes with their necessary source,
headers, callers, tests and docs together. Review exact staged diff and inventory
before each commit; the present aggregate index must not be dumped wholesale.
Each commit must be usable/compiling where applicable and validated on that actual
committed content, without relying on additional uncommitted fixes. Record exact
commit/check identities and material reconciliation; do not invent a tiny-commit
quota or break a cross-cutting API into unusable intermediate states. Preserve
original history/useful current work; no WIP/fix-later commits, build outputs,
private inputs/live Saivage state, or history rewriting for cosmetic ordering.
Independent affected review remains required on stable delivered input.

## Actionable design-led integration handoff

1. After design review, refresh upstream default again, record new exact tip/delta against manifest. Obtain exclusive repository mutation and preserve named pre-rebase reference at then-current authored design HEAD, all local work and failed-check evidence. No force push. Baseline remains d37ce64 narrowly, not a broad runtime gate.
2. Integrate Y's net delta relative to the common ancestor onto a separate branch from actual upstream default tip, not whole main-ai. Preserve original Y branch/full history and preservation refs; do not replay intermediate historical commits or transplant the old Y tree. Reconcile three-way semantics while retaining upstream improvements; the endpoint source map is not a cherry-pick list. main-ai bridge is identical to master at pinned tips; avoid duplicate import. POSIX/headless/target/state deltas are selective candidates with tests and prerequisites.
3. Resolve `debug.cpp` breakpoints/ParseCommand/DEBUG_Loop at their owning primitive: route native typed operations and one stop publisher. Do not retain a second effectful AGENT_BridgePump beside Y service. A small coherent admission/identity slice may be simpler to land during conflict resolution than a throwaway two-owner bridge; preserve old public mode behavior until migrated. Do not force full framework implementation into unrelated device conflicts.
4. Resolve `dosbox.cpp` normal-loop/RunMachine conflicts preserving classified scope registration/unwind and zero-return service, then agent ingress only. Reconcile `callback.cpp` exact child/native lifetimes; never infer safe ancestry from PSP or depth alone. Resolve `debug_lua.cpp`/lean stages preserving post-Lua service ordering, exact lease/owner and poisoned continuation latch.
5. Resolve timer/save conflicts retaining `TIMER_InTickHandlers` list replacement exclusion even if stopped flag changed earlier in batch. Keep legacy unattended save/load and strict state jobs visibly distinct. Preserve GUI/headless availability while prohibiting guest-affecting stopped maintenance in qualified frozen mode. Merge worker/audio changes with freeze contract, not by silently disabling sound.
6. Project structured agent target lifecycle from exact native launch/exit/unwind, including Failed after failed terminate. Pinned upstream OnTargetExited is historical reference, not proof of current integration. Retain conservative failure fencing until native truth resolves it. Permanent session teardown releases already-terminal and teardown-settled slots after exact cleanup (C2), not merely a claim/lease. Refuse another attachment until complete. Keep stale transport generations, Unix endpoint authentication/0600/exact inode cleanup and joins; no stale-socket takeover assumptions in shared hostile paths.
7. At coherent conflict batches build and run affected upstream and Y regressions; record actual old base/new base/result revision, source adjustments, feature portions implemented during rebase and remaining obligations. Review final diff against both parents and this contract branch-by-branch, including errors/exit/load/disconnect. Rerun affected independent review on material contract changes. Source reconciliation after actual rebase is mandatory, not delivered by this pre-rebase document.

## Integration codec reconciliation (working source; not release qualification)

Three strict internal records change because upstream changed their owning native
state. Producers and installers use one new contract; they do not guess how to
import an older payload. Historical evidence for old records remains historical.

- `src/hardware/vga_geometry_record.h`: GE03 is 137 bytes (GE02 was 136),
  retaining the applied display mode as well as model before the 16 geometry
  scalars. Upstream mode-dependent Olivetti/3270 aspect behavior must survive
  reconstruction. Addressing retains existing handler ID 18 and appends 19/20;
  existing IDs are not reassigned. Joined VGA bank/legacy consumers still need
  qualification on the final committed source.
- `src/ints/mouse.cpp`: MM03 and Mouse binding/schema2 retain upstream's four
  AUX packet bytes and pending packet length (0..3), rather than obsolete AUX
  coordinate accumulators. Restore copies the packet without generating input,
  IRQ or callback replay. MM02 is not accepted as MM03.
- `src/fpu/fpu_record.h`, `src/fpu/fpu.cpp`: FP03 is 241 bytes (FP02 was 240),
  FPU binding/schema3. It stores actual upstream regvalid as tag 0/3, rejects
  former impossible tag values 1/2, and preserves the effective-address denormal
  flag. The x86 backend restriction remains; other backends refuse. Native FPU
  description now documents schema3 rather than the superseded schema2.

Exact codec/double checks are not whole-machine continuation or a promise that
old strict archives load into a new build. Strict archive build/schema identities
remain required. No converter, legacy `.sav` compatibility change, runtime
readiness relaxation or cross-release archive guarantee is introduced here.

## Remaining real client/owner decisions

- Intended installed MCP client identity, supported negotiation/tool projection limits and packaging topology (external protocol adapter versus optional returning embedded handler). **Recommendation:** typed tools over native operations first; no sibling dependency. Core contract/interactive Lua need not wait for this deployment selection. Do not assume historical 39ffe231 or sampled sibling is current installation.
- Principal/trust boundary for optional MCP arbitrary Lua and approved filesystem/module exposure. Default disabled; local trusted interactive Lua is required. Decide before enabling remote Lua, not through an alleged sandbox.
- Exact initial supported deployment profile and process-containment service for noncooperative native calls. Preserve selected hardware/sound and strict existing readiness; unknown worker coverage means not advertised, not implicitly removed. Numeric cooperative budgets are finite launch policy, not an architectural blocker.

Settled scope: one exclusive session, direct native operations, RPC projection, immutable own results, load invalidation, Lua within the selected frontend and managed evaluation intents. Concurrent debugger support is removed, not deferred. Internal signatures and coherent slice boundaries remain adaptable. Public RUN policy above is a concrete unresolved behavior choice, not approval of an internal class. Optional native-frame/guest-hybrid/demand r3 redesigns remain optional; historical proposals do not reintroduce concurrency. No consumer adoption/deployment or save/store expansion is authorized by this document delivery.
