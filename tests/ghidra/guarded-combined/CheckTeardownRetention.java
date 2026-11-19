/* SPDX-License-Identifier: GPL-2.0-or-later */
package dosbox.ghidra;

import java.util.List;
import java.util.Map;
import java.util.concurrent.TimeUnit;
import java.nio.file.Files;
import java.nio.file.Path;

/** Real inert host pipe check. The helper never opens a service or creates a DOS target. */
public final class CheckTeardownRetention {
    public static void main(String[] args) throws Exception {
        boolean enabled = Boolean.parseBoolean(args[0]);
        if (enabled) System.setProperty("dosbox.qualification.teardown", "true");
        var p = new OwnedLuaProcess(List.of("/bin/sh", "-c",
            "printf 'trace_ready\\n'; read -r line && exit 11; printf 'child_report 123 reaped exit 0\\n'; exit 7"),
            Map.of(), new StartupDeadline());
        p.publication().get(3, TimeUnit.SECONDS);
        var q = p.teardownObservation();
        if ((q != null) != enabled) throw new AssertionError("opt-in mismatch");
        if (q != null && (!q.host.isAlive() || q.host.info().startInstant().isEmpty() ||
                Files.readString(Path.of("/proc", Long.toString(q.host.pid()), "stat")).isEmpty() ||
                q.stdinClose != null || q.hostExit != null || q.stdoutEof != null))
            throw new AssertionError("unexpected pre-disposal state");
        var f = p.disposeAsync();
        if (p.disposeAsync() != f) throw new AssertionError("disposal not shared");
        var result = f.get(3, TimeUnit.SECONDS);
        if (!result.hostExited() || result.forced() || !"child_report 123 reaped exit 0".equals(result.childReport()))
            throw new AssertionError("stock result changed: " + result);
        if (q != null && (q.host.isAlive() || q.hostExit == null || q.hostExit.result() != 7 ||
                q.stdinClose == null || !q.stdinClose.result() || q.stdoutEof == null ||
                q.hostExit.nanos() - q.stdinClose.nanos() < 0))
            throw new AssertionError("missing close/exit/EOF evidence");
        System.out.println("PASS retained original host, stdin result, waiter exit, actual control EOF; enabled=" + enabled);
    }
}
