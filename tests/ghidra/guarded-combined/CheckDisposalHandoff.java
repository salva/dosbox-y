/* SPDX-License-Identifier: GPL-2.0-or-later */
package dosbox.ghidra;

import ghidra.debug.api.tracermi.TraceRmiAcceptor;
import java.lang.reflect.Proxy;
import java.util.List;
import java.util.Map;
import java.util.concurrent.TimeUnit;

/** No launch offer, debugger service, or DOS child. Tests the real owner callback. */
public class CheckDisposalHandoff {
    public static void main(String[] args) throws Exception {
        String mode = args[0];
        if (!mode.equals("off")) System.setProperty("dosbox.qualification.teardown", "true");
        var host = new OwnedLuaProcess(List.of("/bin/sh", "-c",
            "printf 'trace_ready\\n'; read -r x && exit 11; printf 'child_report 123 reaped exit 0\\n'; exit 0"),
            Map.of(), new StartupDeadline());
        host.publication().get(3, TimeUnit.SECONDS);
        var field = OwnedLuaProcess.class.getDeclaredField("process");
        field.setAccessible(true);
        var actual = (Process)field.get(host);
        var held = ProcessHandle.of(actual.pid()).orElseThrow();
        var start = held.info().startInstant().orElseThrow();
        var acceptor = (TraceRmiAcceptor)Proxy.newProxyInstance(TraceRmiAcceptor.class.getClassLoader(),
            new Class<?>[]{TraceRmiAcceptor.class}, (proxy, method, argv) -> {
                if (!method.getName().equals("cancel")) throw new AssertionError(method);
                return null;
            });
        var owner = new ManagedLuaLaunch(acceptor);
        field = ManagedLuaLaunch.class.getDeclaredField("host");
        field.setAccessible(true);
        field.set(owner, host);
        if (mode.equals("earlier")) owner.disposeAsync().get(3, TimeUnit.SECONDS);
        // Execute the actual action entry, but not while constructing a GUI.
        owner.disposeFromAction(result -> {
            if (!result.hostExited() || result.forced() || !result.childExitConfirmed())
                throw new AssertionError(result);
        });
        owner.disposeAsync().get(3, TimeUnit.SECONDS);
        // The test synchronizes with the dependent callback by capturing the offer
        // itself (not a caller-side wait or a requirement on stock disposal).
        if (mode.equals("action") || mode.equals("conflict")) {
            var slot = DisposalHandoff.class.getDeclaredField("slot");
            slot.setAccessible(true);
            var ref = (java.util.concurrent.atomic.AtomicReference<?>)slot.get(null);
            long end = System.nanoTime() + TimeUnit.SECONDS.toNanos(3);
            while (ref.get() == null && System.nanoTime() < end) Thread.sleep(1);
            if (!(ref.get() instanceof DisposalHandoff.Receipt r)) throw new AssertionError("no callback");
            // The existing stderr drainer may finish after the callback.
            while (r.observation().stderrEof == null && System.nanoTime() < end) Thread.sleep(1);
            if (r.process() != actual || !r.matches(held, start) || r.matches(held, start.plusSeconds(1)) ||
                r.matches(ProcessHandle.current(), start)) throw new AssertionError("incorrect join");
            if (mode.equals("conflict")) DisposalHandoff.offer(r);
            if (DisposalHandoff.take() != (mode.equals("action") ? r : null)) throw new AssertionError("slot result");
        }
        if (DisposalHandoff.take() != null) throw new AssertionError("unexpected or repeated callback");
        System.out.println("PASS inert Dispose: " + mode);
    }
}
