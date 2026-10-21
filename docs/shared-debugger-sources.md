# Shared debugger pinned source map

Review alongside [design](shared-debugger-design.md) and [handoff](shared-debugger-handoff.md). This map records historical pinned source inspection, not a compiled merge or installed-runtime qualification. Its branch comparisons and evidence receipts remain historical; current exclusive-session requirements supersede old arbitration language, not the factual source record.

## Current draft reconciliation (2026-10-21)

The design now permits only one exclusive session/frontend, with interactive Lua
inside that session. Concurrent observers, transfer and multi-client resource
ownership are removed, with no later concurrency phase. Retain connection
generation, exact native invocation and state resource/lease lifetimes; do not
turn them into a replacement controller registry.

Fresh bounded working-file inspection finds a singleton attachment in
`include/native_debug_execution.h`, ordinary continuing-held RPC notification in
`DEBUG_DispatchNativeExecution`, and bridge EXEC routed through
`DEBUG_ExecuteSessionCommand`. These supersede the older array/missing-notification/
unguarded-fallback descriptions only at those exact seams; common effect-owner
coverage, non-success finalization and real caller qualification remain unproven.
`Debugger_LuaRunScriptInStoppedState` still sets local managed evaluation for
ordinary startup scripts; startup is pre-RunMachine, so this is not the reachable
managed entry. Preserve legacy diagnostics and implement managed interactive
evaluation at the existing classified service with later result read/release.
RPC's `target_may_exist` remains a conservative projection to reconcile with exact
native exit/unwind, not a new target state machine. See the handoff for the first
sequential interactive-plus-one-adapter delivery and its evidence boundary.

## Inputs and refresh

Local Y `d37ce64ed66d5be924744828f1612a74a8313ca1` was clean at entry and is the narrowly accepted baseline. Actual upstream default was `refs/heads/master` from `git ls-remote --symref upstream HEAD refs/heads/master refs/heads/main-ai`; successful `git fetch upstream master main-ai` pinned:

- master `479c00d62c9fc1a335ee336446a9231acf088477`
- main-ai `e9943719461a2d49d26ca837658f0dfe621e31a1`
- remote `https://github.com/joncampbell123/dosbox-x.git`

Immutable Git blob IDs for relevant inputs are in [manifest](shared-debugger-inputs.txt). Ref names are discovery conveniences, not review identities. Refresh again at later rebase time; changes since these pins require source reconciliation. No branch was rebased or experimental branch merged here.

## Source-grounded differences and owning seams

| Input | Source / symbols | Actual behavior and contract consequence |
|---|---|---|
| Y | `src/debug/debug_common.h/.cpp`: Debugger_GetStatus, RunInstructionSlices, Step, RunUntilEvent, RunPhase, GetRegisters, SetRegister, breakpoint/target APIs | Direct native primitives already exist. Status stopped predicate is transitional; synchronous decoder slices reject unsupported native callback/exit and poison continuation. Instruction-count fallback can invent one/requested count; managed execution must use actual retirement. Do not make existing limitations disappear by renaming APIs. |
| Y | `src/debug/debug.cpp`: CBreakpoint, DEBUG_Loop, Debugger_LiveGenuineStop, Debugger_LiveEffectiveStopped, predicate stop path | Stop callback publishes native facts and schedules service; exact owner token matters. Current genuine-safe-stop path does not make Unclassified ancestry safe. Consolidate catalogue/event publication here, not per adapter. |
| Y | `src/debug/debug_lua.cpp`: Debugger_LuaStep, Debugger_LuaRunUntilEvent, Debugger_LuaRunScript, LiveSlice, LiveSliceBody | Standalone script creates/opens/closes Lua state; persistent-local is a distinct admitted service mode. Synchronous execution is denied in LIVE/predicate service. LiveSlice snapshots pending job/lease before Lua body, then LeanAdvance after unwind while service is still active; this ordering is essential. |
| Y | `include/machine_service.h`: Coordinator::admission/service/relation; `src/dosbox.cpp`: DOSBOX_RunMachine/service hooks | Classified RootGuest/ShellExec ancestry; service after zero loop return, active flag during callback. Numeric depth alone is not membership. Worker queue thread binding cannot replace this proof. |
| Y | `include/native_control_owner.h`: Owner::acquire/matches/release, diagnosticEffectAllowed | Exact token/epoch/lease generation exclusivity; pinned acquisition skeleton is not full target/provenance authority. Preserve native effect gates; exclusive diagnostic attachment does not establish this archive lease. |
| Y | `src/debug/lean_live.inc`: LeanState, LeanCheckE, LeanAdvance, readiness sampler | Existing strict frozen save/load/inspect, retained slot, exact owner/deadline, resource acquisition and native stages. LeanSettle (71–100) closes writer/cursor/FDs and releases lease but retains job ID; LeanState admission (~591) rejects that ID and LeanJobControl release (657–667) clears the terminal job. The debug_lua.cpp close path (2703–2714) calls LeanSettle after Lua close, not terminal-slot release. Settlement/transport close alone therefore does not implement the designed permanent native attachment teardown: extract exact cleanup AND final slot release below Lua. Readiness is not a future admission lease. FD/lease may exist before stages; failed admission/evaluation is not necessarily host-effect-free. Extract below Lua, do not fork state engines. |
| Y | `src/cpu/callback.cpp`: real/far interrupt and shell EXEC callbacks; `src/hardware/pic.cpp`, `src/hardware/mixer.cpp`, `src/gui/sdlmain.cpp` | Live recursive native callers and host/device workers exist. Retained callbacks/suffixes are not archiveable. Frozen worker closure needs real qualification; debugger stopped/GUI absent is insufficient. |
| Y | `lua-debugger/api_spec.md`; `docs/lua-live-control-api.md`; `docs/lua-execution-lifetimes.md` | Installed legacy standalone/LIVE/automation contracts are distinct; lifetime correction is proposed where labelled. Synchronous callback poison is process-lifetime. Preserve old mode restrictions during staged migration. |
| master AND main-ai | `src/debug/debug_mcp.h/.cpp`: ControlServer_Start/Poll, ProcessControlCommand, DEBUG_ExecuteCommand | Same bridge blobs at these two tips. DOSBox is a TCP client to loopback external server; thread reconnects/queues lines, main thread polls PING/BREAK/EXEC. EXEC uses debugger text parser/output capture; resume sends OK/drains before execution, not terminal execution truth. Not embedded MCP SDK or JSON-RPC agent. Legacy resume acknowledgement must not become native completion. |
| master | `include/agent/*`, `src/agent/*` | Structured agent already exists on master, not exclusively experimental main-ai. Compare branch deltas, not just presence. Keep useful typed pieces while replacing ownership. |
| main-ai | `src/agent/debugger/debugger_adapter.cpp`: RequireEmulationThread, Continue/Pause/Step, ResolveMemoryAddress, StartTargetAtEntry, TerminateTarget | Continue still parses RUN; Pause/Step call native debugger hooks; register/memory mostly direct. Segmented modes and protected descriptor/paging checks differ from Y resolved-address model. Memory-change breakpoint requires heavy-debug, disallows once/physical. Writes preflight then mutate/reread, not rollback. Start uses controlled C mount/DEBUGBOX with synchronous lifetime; terminate validates PSP ancestry and retries native builtin unwind. Reuse checks, not nested front-end execution. |
| main-ai | `include/agent/agent_protocol.h`, `src/agent/protocol/agent_protocol.cpp`, `src/agent/server/agent_server.cpp`: HandleJsonRpcImpl, SubmitEmulationCommandWithState, OnTargetExited, RequireRestart | Structured JSON-RPC session/operation state, canonical request fingerprints, deferred waits and lifecycle generation. OnTargetExited (3134–3183) under an active EmulationLease clears restart_required after DEBUGBOX return, but only Running/Stopped sessions proceed to breakpoint deletion/trace cleanup and Exited operation projection. Failed termination (1952–1956) sets Failed and requires restart; later return in Failed clears that fence then skips cleanup at the state guard. This is not unconditional resource retirement; deletion errors are not proof of successful cleanup either. Preserve useful lifetime checks but implement the design's projection-independent native cleanup. `session.stop` Starting/Failed fast paths are projections, not universal proof guest is gone; native target truth must dominate. |
| main-ai | `src/agent/bridge/agent_bridge.cpp`: EmulationThreadQueue::Bind/SubmitAfter/Pump/Shutdown | Thread-bound queue, delayed commands, each pump samples pending count; shutdown drops queued commands. No classified ancestry or frozen-worker proof. Retain data ingress and generation fencing; settle native accepted operations explicitly before shutdown, not by dropping them. |
| main-ai | `src/agent/transport/local_transport.cpp`: UnixSocketTransport, PeerIsCurrentUser, Listen, CloseDescriptors, Stop | POSIX absolute path, same-effective-UID peer credentials, mode 0600, nonblocking socket/wake pipe, worker joins and inode/device-scoped unlink. Preserve independent endpoint ownership and auth. Stale-path probing is not a hostile-directory race guarantee; use exclusive/private endpoint parent, do not destroy live competing endpoint. Windows named pipes remain separate platform code. |
| main-ai | `src/debug/debug.cpp`: DEBUG_HasTerminal, DEBUG_Hotkey_Handler, DEBUG_Loop, DEBUG_Init | Auto headless when agent configured/no terminal; avoids curses/keyboard and ignores hotkey. Programmatic stop remains. DEBUG_Loop pumps RPC and MCP, still GFX_Events/PIC_runIRQs when stopped: not proof of frozen state. Preserve POSIX availability without adopting this as safety model. |
| main-ai | `src/dosbox.cpp`: Normal_Loop, DOSBOX_RunMachine | Agent queue pump at normal-loop top; bridge attach on RunMachine. Must reconcile with Y's classified service, not run both effect dispatch paths. |
| main-ai | `src/debug/debug.cpp`: SAVESTATE/LOADSTATE ParseCommand branch; `src/misc/savestates.cpp`: SaveState_Unattended; `include/timer.h`, `src/hardware/pic.cpp`: TIMER_InTickHandlers | Legacy state commands require stopped and reject while tick-handler list is being walked; load replaces that list. Unattended wrapper suppresses dialogs/declines confirmations, returns bool and restores menu settings via scope. It does not establish strict fresh-process transactional guarantees. Preserve callback-list hazard even in a batch BREAK+LOAD; enqueue later safe service rather than trusting changed stopped flag. |

Relevant main-ai delta over master is 14 files / 873 insertions / 62 deletions for the inspected debugger/agent/dosbox/state/timer-header subset (not whole branch): POSIX socket transport, target-exit/termination lifetime and headless/state handling. Not all integration is absent from master; external bridge is unchanged. Full endpoint diff is not a replay/merge plan.

## Historical evidence and r3 disposition

Read `docs/PROJECT-HANDOFF.md` and `tests/fresh-process/README.md`: prior automation-1 installed Lua FD route, not MCP. Preserve narrow manifest/immediate-restore evidence and incomplete profile/device/runtime qualifications; current design does not rerun them. Priority 1 accepted narrowly at Y pin is not full project qualification. Prior printer failure/repair, unsupported profiles, component partial-install poison, publication/durability uncertainty and input/resource ownership limitations remain their cited scope. No broad historical gate is added here.

Read all of imported F01 `01-analysis-r3.md`, `02-design-r3.md`, `03-plan-r3.md` under `docs/design-alternatives/dosbox-y-demand-mcp-design-20261020/F01-demand-mcp/`:

- **Adopt design principles:** returning evaluators before native work, exact hold versus persistence authority, no hidden guest execution to get saveable, frozen worker closure, precise publication/install truth and explicit later run after fresh load. Preserve distinct guest/service versus persistence/service stacks and entry-sampled jobs.
- **Do not adopt as prerequisite:** sibling `handler.attach`/trusted completion API, demand-mcp-1 mode, two Lua-only tools, same-process stdio ownership, turn-flush transaction, input-arrival-ends-every-run, detailed watchdog constants and full new grant checkpoint matrix. Those are a larger opt-in candidate, not shipped interfaces or requirements of thin shared-core design.
- **Choose simpler current contract:** typed operations accepted natively with immutable receipts; only explicit stop/cancel interrupts running work, not every protocol poll. Optional Lua execution intent commits on successful evaluator unwind, not full transport flush. No automatic replay after lost response. Context restrictions can reject unsafe operations instead of implementing universal unsafe continuation support.
- **Retain empirical obligations at the applicable delivery:** real enabled-worker freeze, public execution/native noncooperation policy, actual installed client/version/framing/projection/permissions and exclusive-session lifetime checks with sequential adapters. Cooperative timeouts cannot promise in-place hard preemption; if selected deployment needs hard bounds, decide containment at its exact process boundary with honest unknown effects. Do not silently treat historical pinned Saivage/sibling samples as current installed client facts. Imported alternative packets are historical references, not authority for concurrent debugger features.

## Investigation evidence and qualifications

Successful remote refresh: `work:///cards/card-b-a/processes/proc-b933fc810e0d/stdout.log` and `stderr.log`. Direct source inspections: `proc-b876d5f2b278` (server/bridge/state comparison), `proc-ed45d04f8c4b`, `proc-b7f802718010`, `proc-7238f4462c55`, `proc-f9f52a9b1f2d` stdout logs under the same process URL prefix. Partial inline heads were read through their actual returned URLs. These are inspection evidence, not test passes.

An initial work-area archive used nonexistent `src/hardware/savestates.cpp` and failed; extraction retry omitted it and succeeded, later inspection used actual `src/misc/savestates.cpp` via Git objects. Two direct show probes used nonexistent flat agent paths; corrected to `src/agent/bridge/agent_bridge.cpp` and `transport/local_transport.cpp`. Final sequential shell exit 0 did not erase these earlier probe failures. No missing interface was inferred from failed probes. Work-area source subset is disposable and not authoritative; manifest Git objects are the review source.
