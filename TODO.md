# DOSBox-Y project priorities

Owner direction, 2026-10-20; exclusive-debugger scope corrected 2026-10-21. Follow these priorities in order. This is the
independent DOSBox-Y project's work list; the existing upstream `TODO` file is
background, not an instruction to complete every DOSBox-X feature first.
Execution has been separately authorized. Updating this list does not request a
restart or another Run.

## 1. Finish work already underway and establish a stable baseline

- [ ] Read the [ownership handoff](docs/PROJECT-HANDOFF.md), native
  [test/reproducer index](tests/fresh-process/README.md), and current source changes.
  Identify the uncommitted work already underway at the original handoff/first
  Run, its intended scope and directly related unfinished repairs. Do not interpret
  all unmet handoff commitments as work to complete before the rebase.
- [ ] Finish and validate that bounded work, including necessary related fixes,
  regression checks, documentation and independent review. Preserve useful work
  and failure evidence; do not discard changes merely to obtain a clean tree.
  Preserve useful work produced by the subsequent broader investigation, but do
  not turn that investigation's expanded task list into baseline requirements
  just because it was started before this clarification.
- [ ] Record broader profile/device coverage, full lean1/EMS/XMS qualification,
  packaging expansion and other unimplemented handoff ambitions as known deferred
  work unless a concrete defect directly blocks the bounded baseline. Such items
  must not gate the shared-debugger design or rebase merely because full historical
  acceptance remains unmet. This defers work; it does not declare unsupported or
  untested behavior correct, weaken an existing supported contract, or authorize
  advertising broader capabilities. Escalate an actual blocking defect or scope
  tradeoff with precise evidence, rather than expanding the goal automatically.
- [ ] Commit coherent, validated results and record what was actually closed,
  any remaining limitations, and the source/test evidence. Reach a clean,
  understood baseline for this scoped work before proceeding. A stable baseline
  is not full project/product qualification. The optional continuation redesigns
  are not unfinished implementation commitments.

## 2. Design a shared debugging framework before the rebase

- [ ] Map the current DOSBox-Y debugger/Lua/automation owners and the intended
  upstream integration seams using pinned source revisions. Inspect both
  `upstream/master` and relevant `upstream/main-ai` changes: the external-MCP
  debugger bridge, structured RPC agent, POSIX/headless support, target lifetime
  fixes and save/load callback ownership. Do not mistake these distinct interfaces
  for an already unified debugger or merge the entire experimental branch.
- [ ] Design a shared native debugging core with thin interactive, MCP and Lua
  interfaces. Reuse existing debugger primitives rather than implementing three
  independent controllers. Account explicitly for upstream's structured RPC agent:
  decide how it integrates or which parts are reused, without accidentally adding
  another independent execution owner.
- [ ] Settle execution/stop/step ownership, breakpoint and observation semantics,
  session lifetime, events/results and errors/cancellation for ONE exclusive
  debugger session/frontend. Refuse a second attachment until full detach and
  cleanup, including observer-only clients. Remove concurrent multi-debugger
  features from the design, not postpone them: no control transfer, per-client
  breakpoint ownership or shared-stop demonstration. Define how operations reach the emulator's
  correct execution context and how frozen-state/save/load boundaries remain
  correct. Avoid raw-text parsing as the shared internal API, competing control
  loops, implicit execution and recursive cross-front-end execution.
- [ ] Treat Lua as a reusable scripting facility over shared debugger operations,
  not a private implementation of another debugger. Require Lua expression/script
  execution within the selected interactive session (not a competing Lua debugger
  requiring control handoff), with explicit context lifetime,
  errors/output and execution restrictions. Assess Lua exposure through MCP as
  well; do not bypass shared ownership or stopped-state requirements.
- [ ] Produce and independently review a concrete source-grounded architecture,
  API/lifecycle contracts, representative interaction traces and phased
  implementation/validation plan. Prefer direct shared operations and adapters
  over a speculative plugin framework. Complete this design before rebasing;
  use it to guide semantic conflict resolution, revising source-specific details
  against actual upstream code. This stage does not require implementing the
  whole redesign before starting the rebase.

## 3. Rebase DOSBox-Y onto current DOSBox-X

Historical working-input observations below predate this design correction and
may describe different working revisions. They preserve factual implementation
notes, not current requirements to complete claim transfer or multiple frontend
support. See the handoff's current source delta and refresh exact inputs before
mutation; there is no fixed writer/assignment/transfer gate. No runtime acceptance is implied.

Current first-slice implementation and semantic inventory are described in
[exclusive native slice](docs/exclusive-native-slice.md). Direct attachment,
explicit parser ingress and shared interactive/bridge stepping replace the old
Claim prototype described below; continuous public RUN is no longer subject to
the prototype ceiling. Exact build/runtime receipts and delivery identity belong
to the delivering card status. This progress is not whole-integration acceptance.

The bounded structured-RPC follow-on is draft, not independent acceptance:
launch waits for the existing eligible machine boundary rather than nesting
under shell keyboard/idle callbacks; terminal projection precedes native result
retirement; selected PSP termination and subsequent shell/native cleanup, not
ordinary execution completion, publish target absence. Actual author RPC probes
cover entry/step/continue/breakpoint/over, natural exit/new target/terminate,
nested child return and resident-target uncertainty. The card status carries
exact inputs and remaining error/loss/identity/candidate obligations. This does
not migrate the remaining priority3 managed-held Lua or other lifecycle joins.

Recorded working input: `integrate/card-c-a-upstream-net-delta` at upstream
`479c00d62c9fc1a335ee336446a9231acf088477`, with preserved, uncommitted
three-way reconciliation and native execution prototype. Interactive/Agent/bridge
step admission (including the held manual toggle) and standalone Lua post-close intent are partial migrations;
legacy synchronous Lua/common execution and recursive wait still remain. Parser
INT/INTT now enqueue interrupt delivery for post-ingress activation: INTT holds
without a decoder call, INT installs its return breakpoint and continues under
that same grant. Bridge INT/INTT now use exact connection attachment/claim
admission with existing expression/byte conversion, not Interactive parser fallback. Resume/watch/VRT
leave held projection and retrace/UI/loop setup unchanged until activation.
Heavy-debug LOG variants also enqueue resume: logging file/format/count setup is
activation-only, and failed open settles with no decoder entry/resume. A single
request-owned cleanup primitive closes logging before terminal publication on
held stop, exception, continuation denial and exact invocation departure. Exact
Active attachment loss latches failure before hold and closes owned logging before
terminal publication; broader attachment instrumentation cleanup remains open.
Over/INT now retain the exact internal temporary-breakpoint ID they create in the
sole execution slot's cleanup scope; completion/loss/exception removes that ID,
never a reused visible breakpoint. Bridge
LOG variants use the exact connection claim before expression evaluation, enqueue
Bridge-owned logging and retain terminal ownership through resume completion.
The
native resume/watch/run-to dispatcher now retains Active through subsequent
normal-loop slices until an observed held stop rather than releasing after its
first callback. Shared decoder entry counts remain calls, not retired instructions.
Bridge Active polling permits BREAK/PING and refuses EXEC effects. Bridge STEPIN
and resume explicitly acquire a claim against the exact connection attachment
and current held checkpoint; other legacy facade callers still auto-acquire.
Ordinary bridge EXEC remains an untyped parser fallback and is not accepted
shared edit/observation admission. RPC
`execution.pause` uses the existing queue's stop-only classification so it can
publish a stop while ordinary commands remain deferred under Active; Pending
still pumps neither. These are
uncommitted seam-tested repairs, not exact-attachment lifecycle acceptance. The
held DEBUG_Loop turn no longer services PIC IRQs or implicitly resumes on CS:IP
change, and returns immediately after host events admit native execution.
Shared decoder/callback policy boundaries now serve normal and debugger paths.
F11/F10 admission precedes register/UI/exitLoop changes, and F5 only enqueues and
returns. A continuing grant can settle only at its exact machine invocation's
return seam, even after its initial dispatch frame has returned; nested held
projection alone is insufficient. Claim invocation fields are validated on
enqueue/release. These extracted-fixture checks are not real interactive or
multi-front-end vertical qualification. Independent decoder-entry, virtual-time
and monotonic wall ceilings now bound continuing grants; expiry holds and settles
at the same return seam, and cannot be undone by watch-mode activation. They do
not measure actual retirement or establish event arbitration/full freeze. Public
resume/result presentation and retirement accounting remain unfinished.
This is not foundation acceptance or an integrated commit. Exact connection
ownership, continuing grants, observation/state joins, R1/R2, real shared-owner
verticals and committed-input validation remain required. See the
[implementation handoff](docs/shared-debugger-handoff.md); do not commit the
aggregate index wholesale or restart/discard the reconciled input.

- [ ] Refresh the GitHub `upstream` remote and determine its actual default
  branch at execution time. It currently exposes `master`, not `main`:
  `https://github.com/joncampbell123/dosbox-x.git`.
- [ ] Integrate the finished DOSBox-Y net contribution relative to its common
  ancestor onto a separate branch from the refreshed upstream default tip, in a
  small justified number of coherent changesets. Here “rebase” means upstream
  integration, not replay of intermediate historical commits. Preserve the
  original source branch and full history, original preservation refs and all
  useful local work. Coordinate exclusive
  repository mutation; do not rewrite a branch while another agent or process
  is modifying it. Resolve conflicts deliberately, preserving intended DOSBox-Y
  behavior while incorporating upstream changes; do not blindly choose one side.
- [ ] Resolve architectural conflicts using the shared-debugger design, introducing
  the relevant coherent foundation during integration rather than reconciling
  competing legacy controllers first and postponing architecture. Avoid throwaway
  repairs; do not force the entire redesign into an unrelated conflict. Preserve
  intended behavior, validate affected paths at coherent boundaries and document
  material decisions, design adjustments and framework portions implemented.
  Escalate actual scope or capability tradeoffs, not ordinary reconciliation.
- [ ] Introduce the reviewed shared native foundation as part of this net-delta
  integration, migrating relevant interactive/Lua/structured-RPC/external-bridge
  paths onto common ownership, execution/stop, observation/instrumentation and
  frozen-state boundaries. Guarded parallel legacy controllers alone do not
  satisfy this stage. Remaining feature completion and installed qualification
  follow on that foundation in stage 4; not every later feature gates the first
  coherent foundation slice.
- [ ] Deliver the first usable slice as real exclusive native step/hold through
  interactive and ONE actual existing adapter, used separately and sequentially.
  Record exact complete candidate/build/runtime evidence and land a clean usable
  semantic commit; migrate remaining callers in coherent slices afterwards.
  Refuse competing raw effects at the shared native owner, complete native
  terminal publication to the selected adapter before result release, and preserve
  public RUN/STEPIN/terminate and legacy standalone Lua diagnostics. New managed
  Lua uses a real held service entry and reachable later result read, not a
  fabricated startup invocation. Resolve any continuous RUN versus terminal
  finite-budget change explicitly; do not silently stop RUN after one second.
  All-four API completion, full hardware freeze, codec overhaul, persistent Lua
  polish and standard MCP packaging are not first-slice gates. Preserve existing
  state/resource correctness without making archive readiness an attachment gate.
- [ ] Organize integration commits by coherent semantic purpose, keeping required
  source, headers, callers, tests and docs together. Review the exact staged diff
  and file inventory before each commit: the aggregate index is not a commit
  plan. Each commit must compile/be usable where applicable and have relevant
  checks on its actual committed content, without relying on uncommitted fixes.
  Preserve useful work and original history; no WIP/broken partial migrations,
  accidental build/private inputs, history rewrites for cosmetics or wholesale
  staged-tree dump. Record exact commit/check identities and material semantic
  reconciliation in the implementation handoff.
- [ ] Build and run the relevant upstream and DOSBox-Y regression/integration
  checks after the rebase. Review the resulting diff and update affected docs.
  Record old/new base and resulting DOSBox-Y revision, with honest test results.
  Do not force-push rewritten history without separate owner permission.

## 4. Complete the shared debugger framework and MCP support

- [ ] Reconcile the reviewed framework design with the actual rebased code,
  inherited upstream capabilities and any framework portions implemented while
  resolving conflicts. Finish the remaining implementation without duplicating
  completed work. Deliver the common
  native debugger operations and thin front ends, including usable MCP support
  and interactive Lua evaluation/script execution. Preserve and qualify existing
  interactive and Lua behavior rather than building parallel implementations.
- [ ] Evaluate the imported
  [demand-driven embedded MCP r3 proposal](docs/design-alternatives/dosbox-y-demand-mcp-design-20261020/F01-demand-mcp/02-design-r3.md),
  its [analysis](docs/design-alternatives/dosbox-y-demand-mcp-design-20261020/F01-demand-mcp/01-analysis-r3.md)
  and [possible implementation plan](docs/design-alternatives/dosbox-y-demand-mcp-design-20261020/F01-demand-mcp/03-plan-r3.md).
  MCP support is an owner-selected objective; that does not adopt every detail
  of the historical proposal. Reconcile its assumptions with the rebased code and
  the intended current MCP client before agreeing the concrete design and scope.
  Historical alternatives are not authority to restore concurrent debugger
  participation; that feature is outside this design and its roadmap.
- [ ] Implement and document the native/Lua integration, protocol/tool surface,
  packaging, configuration and lifecycle needed for real client use. Reuse
  existing debugger and automation owners where practical. Coordinate changes to
  sibling projects with their owners rather than assuming authority over them.
  Native-frame and guest/hybrid continuation redesigns remain optional; implement
  them only if a concrete need justifies a separately scoped decision.
- [ ] Qualify the actual installed path with a real MCP client: initialization,
  discovery, useful tool calls, execution/stop ownership, errors and cleanup.
  Validate exposed state/save/restore behavior where applicable, preserving
  explicit execution control and existing supported behavior. Unit tests, static
  design approval and successful discovery alone do not establish end-to-end use.
- [ ] Also exercise the real interactive and Lua paths and interactive Lua scripts
  within their selected exclusive session. Exercise other adapters sequentially,
  after full detach; verify second-attachment refusal, native result truth, no
  competing raw effects or stale connection authority, and correct failure/cleanup.
- [ ] Commit the implementation, tests, installation/use documentation and
  evidence of the supported capabilities and limitations. A new DOSBox-Y build
  does not authorize deployment, repinning or session changes in PM or any other
  consumer; adoption remains a separate operation.

## 5. Improve save/store support

- [ ] Assess the current state-saving and loading/restoration support after the
  preceding work. Use the handoff, existing regressions and real consumer needs to
  identify remaining correctness, state-coverage, usability and performance gaps.
  Distinguish observed defects from unsupported profiles and speculative needs;
  agree the improvement scope and acceptance criteria before expanding it.
- [ ] Improve the implementation and public interfaces for saving state to
  storage and restoring it, including MCP access where appropriate. Preserve
  correct machine/device state and explicit execution control. Consider the
  continuation proposals only where an evidenced requirement warrants them, not
  as automatic prerequisites or a mandate for a broad rewrite.
- [ ] Demonstrate useful save/restore through the actual supported interface,
  including different-process restoration, immediate restored-state checks and
  meaningful continuation, plus relevant invalid-input and failure cases. State
  which profiles and cases are qualified; do not infer general correctness from
  an archive being written, a screenshot, or a single successful fixture.
- [ ] Commit the improvements, regression tests and updated API/use/limitations
  documentation, with reproducible evidence and honest remaining gaps. Consumer
  deployment or adoption remains separate from source implementation.
