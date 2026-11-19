# Retained teardown and one-Step qualification candidate

This is an offline review candidate, not an installed overlay or permission to launch. It composes the existing v46 materializer with `retain_teardown.py` and `observe_single_step.py`. Run with independently copied v36 runtime Lua and the pinned `OwnedLuaProcess.java`; the generator checks exact hashes and refuses an existing output directory. No production tree or installed archive is edited.

## Reproduce

Use the ingress archive and Java source identities in `teardown-overlay-evidence.md` and the current card status. Extract `host.lua`, `launch.lua`, `lifecycle.lua`, `managed_wire.lua`, `dosbox/managed_protocol.lua` and the pinned codec/init into a new `base` directory with the same relative paths as the v46 check. `J` is the pinned JDK25.0.5+8 `bin` directory, `S` contains the pinned Java sources, `R` is the ingress runtime root (containing `lib/dosbox-ghidra/lua/5.4`), and `W` is a fresh private scratch directory containing `base`.

```sh
T=tests/ghidra/guarded-combined
python3 -B "$T/retain_teardown.py" "$W/base" "$S" "$W/out"
python3 -B "$T/retain_teardown.py" "$W/base" "$S" "$W/repeat"
diff -r "$W/out" "$W/repeat"
for f in "$W/out/"*.lua; do luac5.4 -p "$f"; done
"$J/javac" -g:lines,source -d "$W/classes" "$W/out/OwnedLuaProcess.java" \
    "$S/StartupDeadline.java" "$T/CheckTeardownRetention.java"
for flag in false true; do
    "$J/java" -cp "$W/classes" dosbox.ghidra.CheckTeardownRetention "$flag"
done
lua5.4 -E "$T/check_teardown_overlay.lua" "$W/base" "$W/out"
python3 -B "$T/check_teardown_sink.py" "$W/out/teardown_sink.lua" "$R" "$W"
```

## What the candidate establishes and what it cannot

- Lua retains the opt-in terminal result and attempts one nonblocking AF_UNIX datagram to a fixed private sink only after `host.run` returns. It does not reply, retry, write a regular file or add a control line. The existing Java waiter does not depend on the diagnostic. Full and absent queues were tested with the generated sender and the pinned luaposix; kernel credentials identify the inert sender PID in the successful case. This is not proof against scheduling delays before process exit, nor a collector or an installed permission/profile check. No datagram or invalid datagram means unknown, not non-delivery.
- Java retains a reference to its actual handle and bounded results at its existing stdin close, waiter and the two drainer EOF branches. The inert test covers default-off and enabled normal stdin/exit/control EOF, same disposal future, unchanged disposal record, and a real distinct exit value. Drainer EOF is what Java observes from the `InputStream`, not proof of native FD3 closure. The nanoTime readings timestamp observation on the Java side; no cross-process causal order follows from PID match or receipt arrival. No additional wait is introduced for diagnostics. No Java export is included: the owner is currently local to `ManagedLuaLaunch`, and the existing disposal callback reports the public `Disposal`, not these slots.
- For a separate fresh one-Step experiment, enable both Lua flags. The initial activation ACK captures the ordinary-real COM load and baseline snap. At the existing reverse-dispatch seam the candidate rejects a non-sole prefix for **evidence only**; it never rejects the stock action. It records the validated native admission generation and the validated sole consumed `step` Wait generation, then binds the exact same-load stopped publication queue entry to its final EndTx ACK and that queue's snap/tx. More reverse work or changed load suppresses the terminal witness. Model tests exercise this path, changed-load and competing-queue suppression, and a receiver failure that does not change exit. They use actual FD3 protocol validation but a doubled Trace RMI/projection boundary. The stock projection appends activation after the initial EndTx, but the later stopped queue ends at EndTx. The witness neither adds a wire occurrence ID nor proves exclusive Java dispatch. It is not designed to survive other actions in a full combined run and does not establish a Java-origin occurrence after uncertain delivery.
- An exact normal disposal decision still needs a one-shot protected collector and a join of the already-retained DURING host/child PID and start samples to the same named owners, Lua structured reap and Java results, plus conservative treatment of unobserved closure. The wire contains PIDs only; native `child_lifecycle.c` `close_io` closes/reset FDs without retaining syscall status. A new post-reap identity lookup cannot reconstruct the reaped start, and an arbitrary new wait, reader, synchronous pre-exit exporter or public-contract change is not authorized here.

## Separate trace-roster path (not admitted)

`GuardedNativeSequence.run` already implements the 0/1/2/1/0 marker/native roster via `combined_installed_sdk.py`, `staticDuring()` and `requireHeld()` on the exact launch. A no-motion variant can branch *before* `execute`, keep the initial STOPPED trace and stable load, run the existing DURING analysis/struct/comment/save/close/reopen work on the distinct Program, and save the exact trace once its transaction has settled. The existing `verifyTracePersistence` cannot be reused verbatim: it demands one mapping plus `WaitKnowledge=KNOWN`, whereas initial publication has no consumed Wait (`UNKNOWN`) and no mapping when `execute` is omitted. The narrow harness alternative is a separate exact DomainFile reopen predicate for initial load/frame/STOPPED, UNKNOWN Wait, no mapping, and exact roster; retain the same away-marker dispose and the mandatory `normalOwnerReapAndChannels()` before reopen/AFTER. Do not substitute connection absence or forced containment for that gate. This route omits Step/Continue/Break and breakpoint mutations, and cannot replace the complete proof. It is a concrete source route, not a delivered runtime result, and should not be installed before the independently reviewed normal-disposal gate is available.
