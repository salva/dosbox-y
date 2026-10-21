# F01: unhandled standalone synchronous decoder return

`red.lua` preserves the original actual stopped-Lua discriminator (including its
historical absolute dispatcher path). On baseline 05ea262 / binary SHA256
59c6ad5d91bf6543f4457b119994bef527ce651ce8b5fff5dc3041b05328ec52 it observed
callback 27 at F000:C9B0 become a successful step at C9B4 and another at C9B8.
It is diagnostic history, not an expected-success regression or golden.

## Running focused regressions

From repository root with a finite card work directory in
`SAIVAGE_CARD_WORK_ROOT`, Lua-enabled built `src/dosbox-x`, Xvfb and nasm:

```
python3 tests/stopped-continuation/runtime.py
F01_METHOD=run python3 tests/stopped-continuation/runtime.py
python3 tests/stopped-continuation/native.py
python3 tests/lua-live-control/phase.py
PHASE_CALLBACK_TEST=1 python3 tests/lua-live-control/phase.py
```

- **Actual emulator, standalone public Lua**: runtime.py launches existing explicit
  stopped startup script, finds the first real callback using reads and bounded
  steps only, crosses with step/run under pcall, requires error event and subsequent
  execution denial without IP changes. RCP/0.1 `process_line` executes in that
  actual Lua state and must serialize the same denial. This is not an external
  FD-transport test. No callback exception is raised: the normal core returns a
  callback index. Both success and error are checked, not inferred from exit 0.
- **Extracted production control flow + deterministic native doubles**:
  phase-loop.py covers ordering, exceptions with partial effects, nonzero positive
  and negative returns, instruction limits, breakpoint precedence and durable
  denial. Exceptions are simulated decoder throws, not actual BIOS failures.
- **Lua-controlled internal native fixture**: native.py extracts production native
  step/result functions and exact normal/debugger loop guard preambles. A real
  Lua interpreter invokes the internal fixture under pcall after callback return
  and simulated throw. Decoder/callback/PIC-loop effects are doubles; counters
  require no effects, while host-event pumping remains permitted. This witnesses
  native/manual primitives, not ncurses key handling or a full emulator native
  continuation session. It adds no public production Lua API/host controls.
- **Actual emulator LIVE Lua + FD transport**: phase.py is the pre-existing authored
  COM consumer. Normal no-callback phase still steps/resumes, callback branch
  errors and denies resume. This is independent of standalone acceptance and no
  GAME causality result.

Ownership: runtime.py owns exact emulator/Xvfb Popen handles, 20s emulator bound,
2s Xvfb cleanup grace, finally-block kill/wait fallback. Output receipts and logs
stay in purpose-named card work children; no unrelated process cleanup. There is
no cross-node persistent session or capture/image route. Native tests require
C++ and lua5.4 pkg-config. Their compiler products are disposable work artifacts.

## Provisional native file-intent regression

`python3 tests/stopped-continuation/lua-intent.py` compiles the actual standalone
file evaluation commit/close tail and new Lua bindings against real Lua5.4 and
`NativeDebug::Execution`. It checks evaluation-error abort with zero decoder work,
no intent preparation from finalizers, successful post-close admission, retained
copied results and explicit operation-result release (which leaves the exclusive
attachment selected). Activation/decoder work is a
fixture action: this is not emulator scheduler, exact per-connection attachment,
no-recursion or complete teardown qualification. Existing synchronous APIs and
live-service restrictions remain separate; the new request_step budget is passed
to `DEBUG_Run` as `CPU_Cycles`, not a decoder-call or retired-instruction count.
Production enters the decoder once for this initial slice; actual retirement,
including zero retirement, is not measured by this fixture. The bridge/Lua results currently retain
capacity until explicit release; non-bridge/non-Lua adapters still auto-release.

## Agent admission queue regression

`python3 tests/stopped-continuation/agent-queue.py` compiles the real emulation
queue and its existing multithreaded/delay/shutdown self-test with only native
pending/active state doubled. A command admitting execution ends the pump; a repeated
pump while pending or active executes nothing, and the retained next command executes
once after settlement. The common synchronous instruction path also refuses while
the native slot is Pending/Active, including a callback's attempted nested Step;
this does not migrate the remaining legacy synchronous callers. This is a queue ordering test, not RPC reply, guest
execution, checkpoint freshness, or no-recursion qualification.

## Active stop-queue and callback-lifetime regressions

`python3 tests/stopped-continuation/rpc-stop-queue.py` uses the production
emulation queue with native state doubles. Pending runs neither callback class;
Active selects only explicit stop callbacks, preserving the relative order of
deferred ordinary effects (including effects-stop-effects). Shutdown rejects new
stop submission. The existing queue self-test also runs. This does not prove
attachment authorization, actual RPC pause delivery or native stop latency.

`native.py` also has the doubled callback re-enter the actual dispatcher. Nested
entry must return with the outer grant still in flight, before any settlement or
retirement. It checks stale exact attachment/context refusal without silent
replacement authority. These are owning seam regressions, not
a real emulator multi-frontend witness or complete no-recursion qualification.

## Repair contract / scope

The owning common synchronous loop latches every nonzero nondebug decoder return
and exception for process lifetime. It emits an error without recursive callback
handling. This is mandatory session disposal, not lost-callback recovery.
Already advanced IP cannot justify continuation. The latch gates native step,
callback result tail, normal guest loop, debugger loop and LIVE resume. No new
stop, register change or script exit clears it; native loop guards run before
CPU/PIC work. The debugger's own stop callback remains an ordinary recorded stop.

No exhaustive core/platform coverage, native preemption deadline, external
standalone transport plumbing, PM runtime integration, or actual BIOS exception
injection is claimed. The observed real failure is a returned callback, not a
caught exception. Native exception conversion is explicitly separate evidence.
