# Teardown-only qualification candidate (offline Lua subset)

This overlay records distinctions lost by the stock `child_report`. It does **not** qualify live disposal or Step. It is not installed, and no allocation, application, native child or endpoint was started for this work. The candidate consists of the three generated Lua deltas only; the installed launcher JAR, native library, bridge, and stopped terminal exporter are unchanged.

## What is observed and where

| Owner | Observation | Limit |
|---|---|---|
| Lua entry `launch.lua` | Existing successful `read(0,1)` classified as empty-string EOF or byte, with no second read. Both still return true for disposal. | Does not attribute EOF to a Java caller or prove successful stdin close. |
| `host.lua` | Stop predicate vs reverse terminate, pending exchange at predicate, no-owner/poison/pending skip, Close attempt before request, enqueue at the current generation, and matched success or refusal inside the existing validated callback. Also records turn fault and the existing post-ACK managed EOF path. | The pending stdin-stop takes **poison skip**. Enqueue with no matched result leaves delivery and effects **UNKNOWN**; even observed EOF does not imply a request was not delivered. ACK is not child exit. |
| `lifecycle.lua` | Records return values of **existing** TERM/KILL calls, and return from `child:close_io()` where the existing structured report is formed. | Successful signal call does not establish a caused exit; later exit 0 can still follow escalation. The structured report says `reaped` (PID, exit/signal kind and value) or `unconfirmed`. |
| `host.lua` completion | Orders child close call return (if observed) before local Trace RMI close return, and compares report PID with owner PID. Returns existing report plus opt-in observations after the loop. | PID match is local to the retained lifecycle object, not proof of a start-identity join with DURING. Failure/missing/conflicting facts are UNKNOWN. Native `close_io` returns no status; peer closure and remote handler drain are separate. |

The literal `qualification_teardown=true` opts in; default returns the same three results, with no new output. When enabled, a fixed set of scalars is returned as a fourth in-memory value; no file, stdout protocol line, input, timeout, retry, wait or force is added by the overlay. Only the offline test caller retains the fourth value. The Lua entry does not persist it. Lua source line locations in propagated diagnostics can differ; the test normalizes that prefix, not the diagnostic message.

## Seam that remains outside this candidate

The exact installed `DOSBoxManagedLua.jar` (`adc56c655e0009b98ca0fa0f40a09b801b23307f15803cd474f1d5927223b86e`) `OwnedLuaProcess.lambda$disposeAsync$0` closes `process.getOutputStream()` on the retained host, catches and discards `IOException`, uses the existing 15 s wait and 5 s force path, then waits at most 100 ms for `outputDone` when the host is not alive. It returns `Disposal(hostExited, childReport, forced)`; it does not capture the close outcome or a host exit value. `acceptLine` retains the text `child_report`, not an exact start join; `outputDone` can complete on reader failure as well as EOF. See the pinned [javap](work:///cards/card-t-c-e-a/shell/causal-seam.4wAMdy/owned.txt). `child_lifecycle.c:20,85–102` uses the retained child PID in `waitpid`, then resets FDs after ignoring raw close status. Existing Java no-force, child exit 0, and a later absence sample do not establish clean Close or ordered peer/drainer closure.

A useful **post-exit** result therefore needs a qualified cross-owner handoff, not just serialization of the Lua table: retain the exact Java host identity and outcome at the existing stdin close/wait owner; join host/child start identities to the existing DURING binding and Lua report; capture closure returns or keep them UNKNOWN. It needs a separately reviewed observation path from Lua's terminal value through a retained sink to a post-exit reader. Adding a Lua file write/flush on the owner return path is not neutral to Java's exit/force deadline; adding a control line changes the installed stdout contract and a new drain wait or reader is disallowed. This card has not qualified any such sink/handoff; it does not claim that no cross-owner solution exists. Until then retain `NOT_INDEPENDENTLY_OBSERVED` in the stopped export. Neither this overlay nor a teardown handoff solves the Step sole-occurrence/acknowledged-publication gap ([independent v9](record:///status.md?card=card-t-c-e-g&v=9)).

## Reproduce without running installed components

Use a new empty scratch directory `W`, the absolute path `A` to v36 `ingress.tar` (SHA256 `c16662d3d66a4064b46026d1b3ae6595e978a109e16d1e341044447f8fbfc6cc`), and run from the checkout. The runtime-share members are distinct from the session staging config. Archive and manifest are not supplied to any runtime.

```bash
set -euo pipefail
T=tests/ghidra/guarded-combined
B=tmp/guarded-combined/runtime/share/dosbox-ghidra/lua/5.4
C=tmp/guarded-combined/mcp-modules/lua_repl_mcp
printf '%s  %s\n' c16662d3d66a4064b46026d1b3ae6595e978a109e16d1e341044447f8fbfc6cc "$A" | sha256sum -c -
mkdir "$W/base"
tar xf "$A" -C "$W/base" --strip-components=7 \
  "$B/host.lua" "$B/lifecycle.lua" "$B/launch.lua" "$B/managed_wire.lua" "$B/dosbox/managed_protocol.lua"
tar xf "$A" -C "$W/base" --strip-components=3 "$C/init.lua" "$C/codec.lua"
python3 "$T/materialize_teardown_overlay.py" "$W/base" "$W/frozen"
for f in "$W/frozen/"*.lua "$T/check_teardown_overlay.lua"; do luac5.4 -p "$f"; done
lua5.4 -E "$T/check_teardown_overlay.lua" "$W/base" "$W/frozen"
(
  cd "$W"
  for f in host.lua lifecycle.lua launch.lua; do
    diff -u --label "base/$f" --label "overlay/$f" "base/$f" "frozen/$f" || test "$?" = 1
  done > teardown-lua.diff
  sha256sum base/{host,lifecycle,launch,managed_wire}.lua base/dosbox/managed_protocol.lua \
    base/lua_repl_mcp/{init,codec}.lua frozen/{host,lifecycle,launch}.lua teardown-lua.diff
)
```

[Freeze and check output](work:///cards/card-t-c-e-a/processes/proc-c9233c5664cb/stdout.log), [diff](work:///cards/card-t-c-e-a/shell/teardown-overlay.QzO50R/teardown-lua.diff), [manifest](work:///cards/card-t-c-e-a/shell/teardown-overlay.QzO50R/SHA256SUMS). Diff SHA256 `59d804ad75f72e1ac193b5bac2a7c3955cd572ffffe1e485e197714cf1978d38`. Two materializations were identical. Wrong input and existing output were refused. The actual materialized launcher, full host loop and lifecycle ran under Lua 5.4 (OS/Trace RMI doubles, actual pinned managed wire, protocol and codec, no extracted closures or callback injection). Sixteen stock/default-off/opt-in cases compare poll schedule, channel interests, sends, reads, reaps, signals, close calls, report, output, and launcher exit behavior at the mocked boundaries. Distinguishing negatives include valid refusal, impossible generation match, silent vs EOF without matched result, pending poison skip, no owner, ACK followed by TERM/KILL, wait error, unconfirmed kill deadline, close failure and conflicting reap PID. This does not verify real sockets/processes/timing, Java, post-exit export, exact retained host identity, or installed behavior. It is an author candidate for independent affected review, not a runtime result.
