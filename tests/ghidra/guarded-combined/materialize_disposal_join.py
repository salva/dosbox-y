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

/** Single qualification slot for a fresh JVM. No I/O or collector callback. */
final class DisposalHandoff {
    record Receipt(Process process, java.io.OutputStream stdin, OwnedLuaProcess.TeardownObservation observation,
            OwnedLuaProcess.Disposal disposal) {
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
                && observation.stdinClose != null && observation.stdinClose.result()
                && observation.stdoutEof != null && observation.stdoutEof.result()
                && observation.stderrEof != null && observation.stderrEof.result()
                && observation.hostExit != null && observation.hostExit.result() == 0;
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
    managed = r(managed, '    @Override public void close() { disposeAsync(); }\n', '''    void disposeFromAction(Consumer<OwnedLuaProcess.Disposal> log) {
        if (!Boolean.getBoolean("dosbox.qualification.teardown")) {
            disposeAsync().thenAccept(log);
            return;
        }
        final OwnedLuaProcess source;
        final CompletableFuture<OwnedLuaProcess.Disposal> terminal;
        synchronized (this) {
            // Same monitor as every other initiator, including connection loss.
            source = disposal == null ? host : null;
            terminal = disposeAsync();
        }
        terminal.thenAccept(result -> {
            log.accept(result);
            if (source != null) source.offerActionDisposal(result);
        });
    }
    @Override public void close() { disposeAsync(); }
''')
    opinion = r(opinion, 'owner.disposeAsync().thenAccept(result ->', 'owner.disposeFromAction(result ->')
    retain(lua_base, java_base, dest)
    owner = dest / 'OwnedLuaProcess.java'
    text = r(owner.read_text(), '        TeardownObservation(ProcessHandle host) { this.host = host; }\n', '''        final java.time.Instant start;
        TeardownObservation(ProcessHandle host) {
            this.host = host;
            java.time.Instant observed;
            try { observed = host.info().startInstant().orElse(null); }
            catch (RuntimeException unavailable) { observed = null; }
            this.start = observed;
        }
''')
    owner.write_text(r(text, '    private final TeardownObservation teardown;\n', '''    private final TeardownObservation teardown;
    void offerActionDisposal(Disposal result) {
        if (teardown != null)
            DisposalHandoff.offer(new DisposalHandoff.Receipt(process, process.getOutputStream(), teardown, result));
    }
'''))
    for filename, contents in ((MANAGED, managed), (OPINION, opinion), ('DisposalHandoff.java', HANDOFF)):
        (dest / filename).write_text(contents)


if __name__ == '__main__':
    main(*sys.argv[1:])
