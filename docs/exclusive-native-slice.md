# Exclusive native debugger candidate

This is the first interactive / existing bridge sequential-use slice, not full
priority-3 integration or installed MCP qualification. The implementation consumes
one exact Attachment at the native owner; there is no transferable Claim. Each
parser ingress supplies its attachment explicitly. An empty parser context never
implicitly attaches Interactive. Result release retains the attachment. `DETACH`
and bridge disconnect close admission, stop/unwind any active grant and dispose
session instrumentation before replacement attachment. Disposal includes CPU
SYSENTER/SYSEXIT stop flags and the pending VGA retrace stop, after active work
and live leases drain. These flags are not entries in the breakpoint list.

## Semantic inventory

The candidate is deliberately a dependency closure on upstream
`479c00d62c9fc1a335ee336446a9231acf088477`, not the aggregate index. Its selected
301-path diff was inventoried with `git diff --cached --numstat` using the separate
candidate index. Categories and why they travel together:

* AGENTS.md, TODO.md and four shared-debugger documents preserve engineering and
  design/provenance/remaining-scope requirements. This document records the bounded
  implementation inventory without treating the historical prototype notes as API.
* configure.ac, include/Makefile.am, src/Makefile.am and debug/hardware Makefiles
  supply Lua and native-control compilation/configuration dependencies.
* Native execution, MachineService, callback/CPU and debugger headers/sources own
  exact attachment/context identity, post-command dispatch, decoder/callback unwind,
  continuing grants, cleanup and immutable terminal results. Interactive, bridge,
  Agent and Lua callers must change with their native signatures. Config's header
  includes config.h before conditional fields to prevent translation-unit ABI drift.
* Native ownership/transport/queue/state-job/profile/startup/input/response headers,
  savestates, DOS/drive/memory and state hooks are the retained Y dependencies of
  debug_common and Lua/native state admission. Dropping their implementations while
  keeping their callers would make this candidate unbuildable or weaken existing
  lease/readiness checks. This inclusion does not qualify whole-state restoration.
* Rendering/VGA, sound/MIDI/DMA/PIC/timer, printer/serial, mouse/EMS/XMS/FPU and
  device records provide those linked profile and state implementations. Their
  upstream/Y joins retain upstream runtime fields (GE03/MM03/FP03); qualification
  of full archives/hardware matrices remains parent work. Capture/output closure
  retains Y capture and renderer consumers rather than replacing upstream with an
  old source snapshot. No build/private/runtime artifact is selected.
* lua-debugger dispatcher/predicate contract preserves standalone legacy diagnostics;
  tests/lua-live-control/phase-loop.py supplies the real PTY/Xvfb launcher used by
  focused runtime tests. Only that required helper is selected from that directory.
* stopped-continuation tests cover the changed primitive/callers and actual runtime
  paths. machine-service, native-review-defects, breakpoint identity and state-job
  fixtures preserve relevant resource regressions. Two historical-native headers
  are fixture dependencies, not production compatibility interfaces.

The wider useful aggregate work remains outside this candidate, including most
fresh-process/profile diagnostics, alternative-design packets and other unrelated
uncommitted additions. No original history/ref is discarded. This broad linked
closure is not a claim that all included inherited features are newly qualified.

## Behavior and validation boundary

The selected frontend may perform supported register/memory/breakpoint effects in
an admitted held context. Foreign raw/F9/common effects fail before mutation.
Native state leases and continuation poison remain independent restrictions.
Legacy synchronous startup Lua effects retain their existing NoOwner admission;
queued native work still needs a real invocation/checkpoint. This is not new
managed-Lua startup execution authority. Parent work includes managed evaluation,
remaining RPC target/lifecycle joins, remaining callers and full upstream refresh.

Real `exclusive-runtime.py` uses separate Interactive and Bridge runs, then same
process sequential ownership/reuse: selected edits; local raw/F9 refusal; socket
cleanup and no inherited breakpoint; Interactive attachment blocking Bridge until
DETACH; RUN beyond two seconds then BREAK; Active socket loss and fresh STEPIN;
single nonreplayed QUIT. Native/bridge seam fixtures additionally cover Pending
loss (zero decoder calls), foreign result release, temporary-ID cleanup and failed
send/no replay. Effects are retained, not falsely rolled back on disconnect.

`runtime.py` with default step and F01_METHOD=run exercises actual standalone Lua
callback failure, preserved partial progress and subsequent continuation denial.
Fixtures are identified as extracted/doubled in their output; they are not full
RPC/managed-Lua or installed MCP acceptance. Author verification is not independent
implementation approval. Parent arranges focused non-author review on the stable
commit and owns later integration/qualification. Exact process receipts, tree,
configuration and executable hashes are in the card's delivery status.
