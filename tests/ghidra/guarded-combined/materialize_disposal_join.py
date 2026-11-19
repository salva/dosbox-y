#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Materialize the offline Dispose callback candidate; never install it."""
from pathlib import Path
import sys

from retain_teardown import checked, main as retain, base

MANAGED = 'ManagedLuaLaunch.java'
OPINION = 'DosboxTraceRmiLaunchOpinion.java'
HANDOFF = '''/* SPDX-License-Identifier: GPL-2.0-or-later */
package dosbox.ghidra;

import java.util.concurrent.atomic.AtomicReference;
import ghidra.debug.api.tracermi.TraceRmiConnection;

/** Single qualification slot for a fresh JVM. No I/O or collector callback. */
final class DisposalHandoff {
    // An independent verifier must bind its evidence to this exact receipt and
    // the pre-reopen barrier. This overlay does not provide holder protection.
    interface HolderProtection {
        boolean verifiesExclusiveLifetimeEndedAtBarrier(Receipt receipt);
    }

    record Receipt(Process process, java.io.OutputStream stdin, OwnedLuaProcess.TeardownObservation observation,
            OwnedLuaProcess.Disposal disposal, TraceRmiConnection connection, ManagedLuaLaunch owner) {
        String channelBarrier(ProcessHandle held, java.time.Instant start, TraceRmiConnection heldConnection,
                String joinedChildReport, HolderProtection protection) {
            if (!matches(held, start) || connection == null || connection != heldConnection ||
                !owner.observedDisconnect(connection) || !connection.isClosed() || joinedChildReport == null ||
                !joinedChildReport.matches("child_report [1-9][0-9]* reaped exit 0") ||
                !joinedChildReport.equals(disposal.childReport()) ||
                protection == null || !protection.verifiesExclusiveLifetimeEndedAtBarrier(this)) return "UNKNOWN";
            return "CLOSED_BY_BARRIER"; // not per-FD results, EOF cause, or cross-owner chronology
        }
        // Called only off-path. The live witness must have retained an exact
        // namespace/start-tick/lineage/channel binding independently.
        boolean matches(ProcessHandle held, java.time.Instant start) {
            if (held == null || start == null) return false;
            // ProcessHandle.info() can lose startInstant after exit; it must
            // have been retained before disposal, on both sides of this join.
            return process.toHandle() == observation.host && stdin == process.getOutputStream()
                && held.equals(observation.host)
                && start.equals(observation.start) && !process.isAlive()
                && disposal.hostExited() && !disposal.forced()
                && observation.closedStdin == stdin && observation.stdinClose != null && observation.stdinClose.result()
                && observation.stdoutEof != null && observation.stdoutEof.result()
                && observation.stderrEof != null && observation.stderrEof.result()
                && observation.waitReturned && observation.hostExit != null && observation.hostExit.result() == 0;
        }
    }
    private static final Object CLOSED = new Object();
    private static final AtomicReference<Object> slot = new AtomicReference<>();

    static void offer(Receipt receipt) {
        if (!slot.compareAndSet(null, receipt)) slot.set(CLOSED);
    }

    static Receipt take() {
        Object value = slot.getAndSet(CLOSED);
        return value instanceof Receipt receipt ? receipt : null;
    }
}
'''


def main(lua_base, java_base, dest):
    java_base, dest = Path(java_base), Path(dest)
    managed = checked(java_base / MANAGED, '0f3d807ac4bee52f73fc16b83c66900ed352471d94421971d7fd8721b4b8df5b')
    opinion = checked(java_base / OPINION, '8a6f5e19c8a31980b6689095f31cbe0f346304e203d44d1bacff67f43e7fa4f7')
    r = base.replace
    managed = r(managed, '            Thread.ofVirtual().start(() -> { c.waitClosed(); disposeAsync(); });\n', '''            Thread.ofVirtual().start(() -> {
                c.waitClosed();
                disposeAsync();
                if (Boolean.getBoolean("dosbox.qualification.teardown")) disconnected = c;
            });
''')
    managed = r(managed, '    @Override public void close() { disposeAsync(); }\n', '''    void disposeFromAction(Consumer<OwnedLuaProcess.Disposal> log) {
        if (!Boolean.getBoolean("dosbox.qualification.teardown")) {
            disposeAsync().thenAccept(log);
            return;
        }
        final OwnedLuaProcess source;
        final TraceRmiConnection retainedConnection;
        final CompletableFuture<OwnedLuaProcess.Disposal> terminal;
        synchronized (this) {
            // Same monitor as every other initiator, including connection loss.
            source = disposal == null ? host : null;
            retainedConnection = connection;
            terminal = disposeAsync();
        }
        terminal.thenAccept(result -> {
            log.accept(result);
            if (source != null) source.offerActionDisposal(result, retainedConnection, this);
        });
    }
    private volatile TraceRmiConnection disconnected;
    boolean observedDisconnect(TraceRmiConnection expected) { return disconnected == expected; }
    @Override public void close() { disposeAsync(); }
''')
    opinion = r(opinion, 'owner.disposeAsync().thenAccept(result ->', 'owner.disposeFromAction(result ->')
    retain(lua_base, java_base, dest)
    owner = dest / 'OwnedLuaProcess.java'
    text = r(owner.read_text(), '        TeardownObservation(ProcessHandle host) { this.host = host; }\n', '''        final java.time.Instant start;
        volatile boolean waitReturned;
        volatile java.io.OutputStream closedStdin;
        TeardownObservation(ProcessHandle host) {
            this.host = host;
            java.time.Instant observed;
            try { observed = host.info().startInstant().orElse(null); }
            catch (RuntimeException unavailable) { observed = null; }
            this.start = observed;
        }
''')
    text = r(text, '                    process.getOutputStream().close();\n', '''                    var stdin = process.getOutputStream();
                    stdin.close();
                    if (teardown != null) teardown.closedStdin = stdin;
''')
    text = r(text, '                    process.waitFor(5, TimeUnit.SECONDS);\n                }\n', '''                    process.waitFor(5, TimeUnit.SECONDS);
                } else if (teardown != null) teardown.waitReturned = true;
''')
    owner.write_text(r(text, '    private final TeardownObservation teardown;\n', '''    private final TeardownObservation teardown;
    void offerActionDisposal(Disposal result, ghidra.debug.api.tracermi.TraceRmiConnection connection,
            ManagedLuaLaunch owner) {
        if (teardown != null)
            DisposalHandoff.offer(new DisposalHandoff.Receipt(process, process.getOutputStream(), teardown, result,
                connection, owner));
    }
'''))
    for filename, contents in ((MANAGED, managed), (OPINION, opinion), ('DisposalHandoff.java', HANDOFF)):
        (dest / filename).write_text(contents)


if __name__ == '__main__':
    main(*sys.argv[1:])
