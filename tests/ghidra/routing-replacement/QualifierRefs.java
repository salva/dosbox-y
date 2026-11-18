/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.util.Map;
import java.util.Objects;
import javax.swing.SwingUtilities;
import ghidra.app.services.DebuggerTraceManagerService;
import ghidra.framework.model.Project;
import ghidra.framework.plugintool.PluginTool;

/** Retains publication and selection authorities for the stock zero-native harness.
 *  A checkpoint alone is NOT per-call dispatch evidence. */
final class QualifierRefs {
    private final OwnedClosure.McpOwner owner;
    private final PluginTool frontend, debugger;
    private final Project project;
    private final Object scanner, provider, tcp;
    private final DebuggerTraceManagerService traceManager;

    QualifierRefs(OwnedClosure.McpOwner owner, PluginTool frontend, Project project,
                  PluginTool debugger) throws Exception {
        this.owner = owner;
        this.frontend = frontend;
        this.project = project;
        this.debugger = debugger;
        scanner = Objects.requireNonNull(field(owner.server, "scanner"));
        provider = Objects.requireNonNull(field(scanner, "programProvider"));
        tcp = Objects.requireNonNull(field(owner.server, "tcp"));
        traceManager = Objects.requireNonNull(debugger.getService(DebuggerTraceManagerService.class));
        check();
    }

    private static Object field(Object object, String name) throws Exception {
        return OwnedClosure.McpOwner.field(object, name);
    }

    void check() throws Exception {
        if (!SwingUtilities.isEventDispatchThread()) {
            throw new IllegalStateException("qualifier checks must be on EDT");
        }
        if (frontend == debugger || frontend.getProject() != project || project.isClosed() ||
                field(owner.manager, "server") != owner.server || field(owner.server, "scanner") != scanner ||
                field(owner.manager, "lastScanner") != scanner || field(scanner, "programProvider") != provider ||
                field(provider, "tool") != frontend || field(owner.server, "tcp") != tcp ||
                !Integer.valueOf(8089).equals(field(owner.server, "tcpPort"))) {
            throw new IllegalStateException("owned publication references changed");
        }
        var registrations = (Map<?, ?>) field(owner.manager, "tools");
        var running = project.getToolManager().getRunningTools();
        if (registrations.size() != 1 || registrations.values().iterator().next() != frontend ||
                running.length != 1 || running[0] != debugger ||
                debugger.getService(DebuggerTraceManagerService.class) != traceManager ||
                traceManager.getCurrentTrace() != null || !traceManager.getOpenTraces().isEmpty()) {
            throw new IllegalStateException("not the sole retained zero-native debugger");
        }
    }
}
