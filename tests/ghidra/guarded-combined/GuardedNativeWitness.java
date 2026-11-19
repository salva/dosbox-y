/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.util.*;
import java.util.concurrent.CompletableFuture;
import javax.swing.SwingUtilities;

import ghidra.app.plugin.core.debug.service.tracermi.DosboxSelectionGuard;
import ghidra.app.plugin.core.debug.service.tracermi.TraceRmiHandler;
import ghidra.app.services.DebuggerTraceManagerService;
import ghidra.app.services.TraceRmiLauncherService;
import ghidra.app.services.TraceRmiService;
import ghidra.debug.api.target.ActionName;
import ghidra.debug.api.target.Target.ObjectArgumentPolicy;
import ghidra.debug.api.tracermi.TraceRmiLaunchOffer;
import ghidra.framework.plugintool.PluginTool;
import ghidra.program.model.lang.CompilerSpec;
import ghidra.trace.database.DBTrace;
import ghidra.trace.model.Lifespan;
import ghidra.trace.model.TraceExecutionState;
import ghidra.util.task.Task;

/** Installs no plugins. Uses only the owned GUI tool and existing launch/action seams. */
final class GuardedNativeWitness {
    private final PluginTool tool;
    private final DebuggerTraceManagerService manager;
    private final TraceRmiService rmi;
    private boolean launchIssued;
    private boolean traceSaveIssued;
    private boolean disposeIssued;
    private boolean closeIssued;
    private DBTrace marker;
    private TraceRmiLaunchOffer.LaunchResult owned;
    private final Set<ActionName> issued = new HashSet<>();

    GuardedNativeWitness(PluginTool tool) {
        edt();
        this.tool = tool;
        manager = Objects.requireNonNull(tool.getService(DebuggerTraceManagerService.class));
        rmi = Objects.requireNonNull(tool.getService(TraceRmiService.class));
        if (!rmi.getAllConnections().isEmpty() || !rmi.getAllAcceptors().isEmpty() ||
            !manager.getOpenTraces().isEmpty()) throw new IllegalStateException("dirty inner tool");
    }

    private static void edt() {
        if (!SwingUtilities.isEventDispatchThread()) throw new IllegalStateException("require EDT");
    }

    // Separate retained trace discriminator. Do not use this trace as a native image,
    // wire argument, load receipt, or authority. No other tool receives the object.
    void publishMarker(CompilerSpec compiler, String token) throws Exception {
        edt();
        if (marker != null || !token.matches("owned-[a-f0-9]{32}"))
            throw new IllegalStateException("marker already open or invalid token");
        marker = new DBTrace(token, compiler, this);
        manager.openTrace(marker);
        if (!manager.getOpenTraces().contains(marker) || manager.getCurrentTrace() == marker)
            throw new IllegalStateException("expected inactive open marker");
    }

    void removeMarker() {
        edt();
        var exact = Objects.requireNonNull(marker);
        manager.closeTraceNoConfirm(exact);
        if (manager.getOpenTraces().contains(exact)) throw new IllegalStateException("marker still open");
        exact.release(this);
        marker = null;
    }

    CompletableFuture<TraceRmiLaunchOffer.LaunchResult> issueLaunch() {
        edt();
        if (launchIssued || !rmi.getAllConnections().isEmpty() || !rmi.getAllAcceptors().isEmpty())
            throw new IllegalStateException("launch not available");
        var offers = tool.getService(TraceRmiLauncherService.class).getOffers(null).stream()
            .filter(o -> o.getConfigName().equals("DOSBoxManagedLua12_2")).toList();
        if (offers.size() != 1 || offers.getFirst().imageParameter() != null ||
            !offers.getFirst().getParameters().isEmpty()) throw new IllegalStateException("wrong launch offer");
        var result = new CompletableFuture<TraceRmiLaunchOffer.LaunchResult>();
        launchIssued = true;
        tool.execute(new Task("Owned guarded DOSBox launch", true, false, false) {
            @Override public void run(ghidra.util.task.TaskMonitor monitor) {
                try {
                    result.complete(offers.getFirst().launchProgram(monitor,
                        TraceRmiLaunchOffer.LaunchConfigurator.NOP));
                } catch (Throwable error) {
                    result.completeExceptionally(error);
                }
            }
        });
        return result;
    }

    void bindLaunch(TraceRmiLaunchOffer.LaunchResult result) {
        edt();
        if (!launchIssued || owned != null) throw new IllegalStateException("unexpected launch result");
        owned = Objects.requireNonNull(result); // retain for cleanup even on invalid publication
        if (result.exception() != null || result.program() != null || result.trace() == null)
            throw new IllegalStateException("launch publication failed", result.exception());
        live();
    }

    // Inspect publication without granting effect authority. Explicit GUI snap
    // activation is separate, and every effect still captures a fresh stamp.
    Long settledPresent() {
        edt();
        var result = Objects.requireNonNull(owned);
        if (disposeIssued || closeIssued || !(result.connection() instanceof TraceRmiHandler handler) ||
            handler.isClosed() || !rmi.getAllConnections().contains(handler) ||
            manager.getCurrentTrace() != result.trace())
            throw new IllegalStateException("owned live trace is not selected");
        var trace = result.trace();
        if (trace.getCurrentTransactionInfo() != null) return null;
        long snap = handler.getLastSnapshot(trace);
        return trace.getCurrentTransactionInfo() == null && handler.getLastSnapshot(trace) == snap ? snap : null;
    }

    void selectPresent(long snap) {
        if (!Objects.equals(settledPresent(), snap)) throw new IllegalStateException("publication advanced");
        if (manager.getCurrentSnap() != snap) manager.activateSnap(snap);
    }

    DosboxSelectionGuard.Stamp live() {
        edt();
        var result = Objects.requireNonNull(owned);
        if (closeIssued || !(result.connection() instanceof TraceRmiHandler handler) ||
            !DosboxSelectionGuard.guarded(handler) || rmi.getAllConnections().size() != 1 ||
            !rmi.getAllConnections().contains(handler) || !rmi.getAllAcceptors().isEmpty() ||
            !manager.getOpenTraces().contains(result.trace())) throw new IllegalStateException("wrong native owner");
        var stamp = DosboxSelectionGuard.capture(tool, handler, result.trace());
        if (stamp.coordinates().getThread() == null || stamp.coordinates().getFrame() != 0 ||
            stamp.identity() == null || !Boolean.TRUE.equals(stamp.loadValid()))
            throw new IllegalStateException("missing live frame or load");
        return stamp;
    }

    // Independent expected roster, from the exact bound trace, not the SDK reply.
    String nativeRoster() {
        var stamp = live();
        var result = Objects.requireNonNull(owned);
        if (manager.getCurrentTrace() != result.trace() || marker == null ||
            !manager.getOpenTraces().contains(marker) || manager.getOpenTraces().size() != 2 ||
            !stamp.states().equals(List.of(TraceExecutionState.STOPPED)) ||
            !Objects.equals(settledPresent(), stamp.liveSnap()))
            throw new IllegalStateException("wrong retained DURING roster or unsettled stop");
        var trace = stamp.trace();
        int modules = trace.getModuleManager().getAllModules().size();
        int threads = trace.getThreadManager().getAllThreads().size();
        if (modules < 1 || threads != 1 || trace.getName().equals(marker.getName()))
            throw new IllegalStateException("invalid independent native roster");
        var facts = new com.google.gson.JsonObject();
        facts.addProperty("native", trace.getName());
        facts.addProperty("modules", modules);
        facts.addProperty("threads", threads);
        return facts.toString();
    }

    // Separate positive readback on the actual live trace; snap-local only.
    long markStoppedThread(String token) {
        var stamp = live();
        if (!token.matches("owned-[a-f0-9]{32}") ||
            !stamp.states().equals(List.of(TraceExecutionState.STOPPED)))
            throw new IllegalStateException("marker requires one stopped thread");
        var thread = stamp.coordinates().getThread();
        try (var tx = stamp.trace().openTransaction("Owned retained routing marker")) {
            thread.setName(Lifespan.at(stamp.liveSnap()), token);
            if (!token.equals(thread.getName(stamp.liveSnap()))) throw new IllegalStateException("thread marker readback");
        }
        return stamp.liveSnap();
    }

    private ghidra.program.model.address.AddressRange mappedImage;
    private ghidra.trace.model.Lifespan mappedLifespan;
    private String mappedStaticAddress;
    private java.net.URL mappedStaticUrl;
    private Long mappedLoad;
    private boolean placementIssued;
    private ghidra.trace.model.target.path.KeyPath registration;
    private boolean removalIssued;

    private NativeLoadReceipt loadReceipt;

    // Called after independent PID/ancestry binding, before any action or map.
    void verifyInitialLoad(NativeLoadReceipt receipt) {
        var stamp = live();
        var stop = executionFact();
        var objects = stamp.trace().getObjectManager();
        var module = objects.getObjectByCanonicalPath(ghidra.trace.model.target.path.KeyPath.parse(
            "Processes[guest].Modules[COM]"));
        var frame = objects.getObjectByCanonicalPath(ghidra.trace.model.target.path.KeyPath.parse(
            "Processes[guest].Threads[cpu0].Stack[0]"));
        if (loadReceipt != null || stop.state() != TraceExecutionState.STOPPED || stop.load() != receipt.identity() ||
            module == null || frame == null ||
            !Long.valueOf(receipt.identity()).equals(value(module, stop.snap(), "LoadIdentity")) ||
            !(value(module, stop.snap(), "_range") instanceof ghidra.program.model.address.AddressRange range) ||
            !range.getAddressSpace().getName().equals("ram") || range.getMinAddress().getOffset() != receipt.start() ||
            range.getLength() != receipt.length() || !range.getMinAddress().equals(value(frame, stop.snap(), "_pc")))
            throw new IllegalStateException("initial STOPPED projection disagrees with independent COM receipt");
        loadReceipt = receipt;
    }

    // Map only the exact current observed COM range at the current stopped snap.
    // The caller separately matches the immutable Program and native load receipt.
    void mapCom(ghidra.program.model.listing.Program image, long load) throws Exception {
        var s = executionFact();
        var stamp = live();
        var module = stamp.trace().getObjectManager().getObjectByCanonicalPath(
            ghidra.trace.model.target.path.KeyPath.parse("Processes[guest].Modules[COM]"));
        if (loadReceipt == null || loadReceipt.identity() != load ||
            s.state() != TraceExecutionState.STOPPED || s.load() != load || module == null ||
            !Long.valueOf(load).equals(value(module, s.snap(), "LoadIdentity")) ||
            !(value(module, s.snap(), "_range") instanceof ghidra.program.model.address.AddressRange range) ||
            !range.getAddressSpace().getName().equals("ram") ||
            range.getMinAddress().getOffset() != loadReceipt.start() || range.getLength() != loadReceipt.length() ||
            image.isClosed() || image.getMemory().getNumAddresses() != 5)
            throw new IllegalStateException("missing exact owned COM load and image");
        var from = new ghidra.trace.model.DefaultTraceLocation(stamp.trace(), null,
            Lifespan.at(s.snap()), range.getMinAddress());
        var mapping = Objects.requireNonNull(tool.getService(ghidra.app.services.DebuggerStaticMappingService.class));
        mapping.addMapping(from, new ghidra.program.util.ProgramLocation(image, image.getMinAddress()), 5, false);
        var retained = stamp.trace().getStaticMappingManager().findContaining(range.getMinAddress(), s.snap());
        if (retained == null || !retained.getTraceAddressRange().equals(range) ||
            !retained.getLifespan().equals(Lifespan.at(s.snap())) ||
            !retained.getStaticAddress().equals(image.getMinAddress().toString(true)) ||
            !retained.getStaticProgramURL().equals(
                ghidra.app.plugin.core.debug.utils.ProgramURLUtils.getUrlFromProgram(image)))
            throw new IllegalStateException("wrong retained mapping");
        mappedImage = range;
        mappedLifespan = retained.getLifespan();
        mappedStaticAddress = retained.getStaticAddress();
        mappedStaticUrl = retained.getStaticProgramURL();
        mappedLoad = load;
    }

    private static Object value(ghidra.trace.model.target.TraceObject object, long snap, String key) {
        var value = object.getAttribute(snap, key);
        return value == null ? null : value.getValue();
    }

    private DosboxSelectionGuard.Stamp mappedStop() {
        var stamp = live();
        if (!stamp.states().equals(List.of(TraceExecutionState.STOPPED)) ||
            stamp.trace().getCurrentTransactionInfo() != null || mappedImage == null ||
            !mappedLoad.equals(stamp.identity())) throw new IllegalStateException("wrong mapped load or stop");
        return stamp;
    }

    CompletableFuture<?> placeLoopBreakpoint() {
        var stamp = mappedStop();
        var pc = mappedImage.getMinAddress().add(3);
        var mapping = stamp.trace().getStaticMappingManager().findContaining(pc, stamp.liveSnap());
        if (placementIssued || mapping == null || !mapping.getTraceAddressRange().equals(mappedImage) ||
            !mapping.getLifespan().equals(Lifespan.at(stamp.liveSnap())) ||
            !stamp.trace().getBreakpointManager().getBreakpointsAt(stamp.liveSnap(), pc).isEmpty())
            throw new IllegalStateException("not a fresh mapped placement");
        placementIssued = true;
        return DosboxSelectionGuard.dispatch(stamp, () -> stamp.coordinates().getTarget().placeBreakpointAsync(
            new ghidra.program.model.address.AddressRangeImpl(pc, pc),
            Set.of(ghidra.trace.model.breakpoint.TraceBreakpointKind.SW_EXECUTE), null, null));
    }

    ghidra.trace.model.target.path.KeyPath bindBreakpoint() {
        var stamp = mappedStop();
        var locs = stamp.trace().getBreakpointManager().getBreakpointsAt(stamp.liveSnap(), mappedImage.getMinAddress().add(3));
        if (!placementIssued || registration != null || locs.size() != 1)
            throw new IllegalStateException("ambiguous placement publication");
        var location = locs.iterator().next();
        var path = location.getSpecification().getObject().getCanonicalPath();
        if (!path.toString().matches("Processes\\[guest\\]\\.Breakpoints\\[[0-9]+\\]") ||
            location.getLength(stamp.liveSnap()) != 1 || !location.getKinds(stamp.liveSnap())
                .equals(Set.of(ghidra.trace.model.breakpoint.TraceBreakpointKind.SW_EXECUTE)))
            throw new IllegalStateException("wrong published breakpoint");
        return registration = path;
    }

    CompletableFuture<?> deleteOwnedBreakpoint() {
        var stamp = mappedStop();
        if (removalIssued || registration == null || stamp.trace().getBreakpointManager()
            .getBreakpointsAt(stamp.liveSnap(), mappedImage.getMinAddress().add(3)).stream()
            .noneMatch(loc -> registration.equals(loc.getSpecification().getObject().getCanonicalPath())))
            throw new IllegalStateException("owned registration not present");
        var method = Objects.requireNonNull(stamp.connection().getMethods().all().get("delete_breakpoint"));
        var spec = stamp.trace().getObjectManager().getObjectByCanonicalPath(registration);
        removalIssued = true;
        return DosboxSelectionGuard.dispatch(stamp,
            () -> method.invokeAsync(Map.of("breakpoint", spec)).toCompletableFuture());
    }

    long verifyBreakpointRemoved() {
        var stamp = mappedStop();
        var pc = mappedImage.getMinAddress().add(3);
        if (!removalIssued || !stamp.trace().getBreakpointManager().getBreakpointsAt(stamp.liveSnap(), pc).isEmpty())
            throw new IllegalStateException("owned breakpoint removal not published");
        return stamp.liveSnap();
    }

    // Action admission is not stop evidence. The unchanged Lua owner alone consumes Wait.
    // Once selected and queued, a future failure/timeout never permits reissue.
    CompletableFuture<?> issueExecution(ActionName action) {
        var stamp = live();
        String method;
        TraceExecutionState required;
        if (action == ActionName.STEP_INTO) { method = "step_into"; required = TraceExecutionState.STOPPED; }
        else if (action == ActionName.RESUME) { method = "resume"; required = TraceExecutionState.STOPPED; }
        else if (action == ActionName.INTERRUPT) { method = "interrupt"; required = TraceExecutionState.RUNNING; }
        else throw new IllegalArgumentException("not an audited execution method");
        if (issued.contains(action) || !stamp.states().equals(List.of(required)) ||
            stamp.trace().getCurrentTransactionInfo() != null)
            throw new IllegalStateException("execution not available");
        if (action == ActionName.STEP_INTO) auditEntryInstruction(stamp);
        var actions = stamp.coordinates().getTarget().collectActions(action, null, ObjectArgumentPolicy.CURRENT_AND_RELATED);
        var entry = Objects.requireNonNull(actions.get(method));
        if (entry.name() != action || !entry.isEnabled() || entry.requiresPrompt())
            throw new IllegalStateException("wrong or disabled exact action");
        var prepared = entry.prepareForQueue();
        if (prepared == entry) throw new IllegalStateException("unguarded action");
        issued.add(action);
        return prepared.invokeAsyncWithoutTimeout(false);
    }

    private void auditEntryInstruction(DosboxSelectionGuard.Stamp stamp) {
        // Check native-published bytes at the loaded entry, not static disassembly.
        mappedStop();
        var trace = stamp.trace();
        var frame = trace.getObjectManager().getObjectByCanonicalPath(
            ghidra.trace.model.target.path.KeyPath.parse("Processes[guest].Threads[cpu0].Stack[0]"));
        var entry = mappedImage.getMinAddress();
        if (!entry.equals(value(Objects.requireNonNull(frame), stamp.liveSnap(), "_pc")))
            throw new IllegalStateException("Step is not at the owned COM entry");
        var memory = trace.getMemoryManager();
        for (int i = 0; i < 5; i++) {
            if (memory.getState(stamp.liveSnap(), entry.add(i)) !=
                ghidra.trace.model.memory.TraceMemoryState.KNOWN)
                throw new IllegalStateException("entry bytes not published as KNOWN at current snap");
        }
        var bytes = java.nio.ByteBuffer.allocate(5);
        if (memory.getBytes(stamp.liveSnap(), entry, bytes) != 5 ||
            !HexFormat.of().formatHex(bytes.array()).equals("b83412ebfe"))
            throw new IllegalStateException("wrong published COM bytes at entry");
    }

    // Receipts are read only after trace transactions finish, not while a
    // publication is partially assembled. UNKNOWN is not native Pending itself.
    record ExecutionFact(long snap, TraceExecutionState state, long load,
                         Object knowledge, Object operation, Object result, Object description) {}

    ExecutionFact executionFact() {
        var stamp = live();
        if (stamp.trace().getCurrentTransactionInfo() != null || stamp.states().size() != 1)
            throw new IllegalStateException("execution publication not settled");
        return new ExecutionFact(stamp.liveSnap(), stamp.states().getFirst(), stamp.identity(),
            attribute(stamp, "WaitKnowledge"), attribute(stamp, "WaitOperation"),
            attribute(stamp, "WaitResult"), attribute(stamp, "Execution"));
    }

    private static Object attribute(DosboxSelectionGuard.Stamp stamp, String key) {
        var value = stamp.process().getAttribute(stamp.liveSnap(), key);
        return value == null ? null : value.getValue();
    }

    boolean isStoppedPublication(long snap) {
        if (!Objects.equals(settledPresent(), snap)) return false;
        var trace = owned.trace();
        var threads = trace.getThreadManager().getAllThreads();
        return threads.size() == 1 && threads.iterator().next().getObject().getExecutionState(snap) ==
            TraceExecutionState.STOPPED && Objects.equals(settledPresent(), snap);
    }

    ExecutionFact breakAcknowledgement(ExecutionFact running) {
        edt();
        var trace = Objects.requireNonNull(owned).trace();
        var handler = (TraceRmiHandler) owned.connection();
        var process = trace.getObjectManager().getObjectByCanonicalPath(
            ghidra.trace.model.target.path.KeyPath.parse("Processes[guest]"));
        long snap = running.snap();
        var description = value(process, snap, "Execution");
        var knowledge = value(process, snap, "WaitKnowledge");
        var operation = value(process, snap, "WaitOperation");
        var result = value(process, snap, "WaitResult");
        var threads = trace.getThreadManager().getAllThreads();
        if (handler.isClosed() || threads.size() != 1 ||
            threads.iterator().next().getObject().getExecutionState(snap) != TraceExecutionState.RUNNING ||
            !"Break acknowledgement: accepted; not a stop result".equals(description) ||
            !"UNKNOWN".equals(knowledge) || !"UNKNOWN".equals(operation) || result != null ||
            !Long.valueOf(running.load()).equals(value(process, snap, "LoadIdentity")))
            throw new IllegalStateException("no matching retained Break acknowledgement");
        return new ExecutionFact(snap, TraceExecutionState.RUNNING, running.load(), knowledge, operation, result, description);
    }

    ExecutionFact requireStopAfter(ExecutionFact prior, String operation, String cause, Long breakpoint) {
        var stop = executionFact();
        if (stop.snap() <= prior.snap() || stop.load() != prior.load() ||
            stop.state() != TraceExecutionState.STOPPED || !"KNOWN".equals(stop.knowledge()) ||
            !operation.equals(stop.operation()) || !(stop.result() instanceof String receipt))
            throw new IllegalStateException("no matching newer consumed stop");
        var result = com.google.gson.JsonParser.parseString(receipt).getAsJsonObject();
        if (!"stopped".equals(result.get("state").getAsString()) ||
            !cause.equals(result.get("reason").getAsString()) ||
            (breakpoint == null ? result.has("breakpoint_id") :
                !result.has("breakpoint_id") || result.get("breakpoint_id").getAsLong() != breakpoint))
            throw new IllegalStateException("wrong native stop cause or breakpoint");
        return stop;
    }

    void requireLoopPC() {
        var stamp = mappedStop();
        var thread = stamp.coordinates().getThread();
        var stack = stamp.trace().getStackManager().getLatestStack(thread, stamp.liveSnap());
        var frame = stack == null ? null : stack.getFrame(stamp.liveSnap(), 0, false);
        var pc = mappedImage.getMinAddress().add(3);
        if (frame == null || !pc.equals(frame.getProgramCounter(stamp.liveSnap())))
            throw new IllegalStateException("unexpected native PC after execution");
        var memory = stamp.trace().getMemoryManager();
        var bytes = java.nio.ByteBuffer.allocate(2);
        if (memory.getState(stamp.liveSnap(), pc) != ghidra.trace.model.memory.TraceMemoryState.KNOWN ||
            memory.getState(stamp.liveSnap(), pc.add(1)) != ghidra.trace.model.memory.TraceMemoryState.KNOWN ||
            memory.getBytes(stamp.liveSnap(), pc, bytes) != 2 ||
            !HexFormat.of().formatHex(bytes.array()).equals("ebfe"))
            throw new IllegalStateException("wrong published loop bytes");
    }

    CompletableFuture<Void> saveOwnedTrace() {
        var stamp = live();
        if (traceSaveIssued || stamp.trace().getCurrentTransactionInfo() != null ||
            !stamp.states().equals(List.of(TraceExecutionState.STOPPED)))
            throw new IllegalStateException("trace save requires a coherent stop");
        traceSaveIssued = true;
        return manager.saveTrace(stamp.trace());
    }

    // Normal disposal is distinct from the fallback close below. The caller
    // must independently verify exact native and Lua child reaps.
    TraceRmiLaunchOffer.LaunchResult issueDisposeWithoutSelection() {
        edt();
        if (disposeIssued || closeIssued || owned == null || owned.exception() != null ||
            rmi.getAllConnections().size() != 1 || !rmi.getAllConnections().contains(owned.connection()))
            throw new IllegalStateException("no exact owned connection to dispose");
        var actions = tool.getAllActions().stream()
            .filter(a -> "DOSBox".equals(a.getOwner()) && "Dispose DOSBox Lua host".equals(a.getName()))
            .toList();
        // The installed trace manager defaults ensureActiveTrace=true. Use
        // the inert marker to move away from native selection without closing
        // the native trace or changing that manager preference.
        var away = Objects.requireNonNull(marker);
        manager.activateTrace(away);
        var context = new docking.DefaultActionContext();
        if (manager.getCurrentTrace() != away || actions.size() != 1 ||
            !actions.getFirst().isEnabledForContext(context))
            throw new IllegalStateException("no exact selection-independent dispose action");
        disposeIssued = true;
        actions.getFirst().actionPerformed(context);
        return owned;
    }

    // Only after normal disposal and external reap verification. Reopen the
    // actual saved DomainFile, never another similarly named open trace.
    void verifyTracePersistence(ExecutionFact stop) {
        verifyPersisted(reopened -> {
            var process = reopened.getObjectManager().getObjectByCanonicalPath(
                ghidra.trace.model.target.path.KeyPath.parse("Processes[guest]"));
            var saved = reopened.getStaticMappingManager().getAllEntries();
            var mapping = saved.size() == 1 ? saved.iterator().next() : null;
            if (process == null || !Long.valueOf(stop.load()).equals(value(process, stop.snap(), "LoadIdentity")) ||
                !Objects.equals(stop.operation(), value(process, stop.snap(), "WaitOperation")) ||
                !Objects.equals(stop.result(), value(process, stop.snap(), "WaitResult")) ||
                !"KNOWN".equals(value(process, stop.snap(), "WaitKnowledge")) ||
                mapping == null || !mapping.getTraceAddressRange().equals(mappedImage) ||
                !mapping.getLifespan().equals(mappedLifespan) ||
                !mapping.getStaticAddress().equals(mappedStaticAddress) ||
                !mapping.getStaticProgramURL().equals(mappedStaticUrl))
                throw new IllegalStateException("wrong persisted mapping or stop");
        });
    }

    ghidra.framework.model.DomainFile savedTraceFile() {
        var stamp = live();
        var file = stamp.trace().getDomainFile();
        if (!traceSaveIssued || file == null || file.getParent() == null || file.isChanged() ||
                stamp.trace().getCurrentTransactionInfo() != null)
            throw new IllegalStateException("no settled exact saved DomainFile");
        return file;
    }

    void verifyInitialTracePersistence(ghidra.framework.model.DomainFile saved, ExecutionFact held,
            NativeLoadReceipt load) {
        if (!Objects.equals(saved, owned.trace().getDomainFile()))
            throw new IllegalStateException("saved DomainFile changed across disposal");
        verifyPersisted(reopened -> {
            long snap = held.snap();
            var objects = reopened.getObjectManager();
            var process = objects.getObjectByCanonicalPath(
                ghidra.trace.model.target.path.KeyPath.parse("Processes[guest]"));
            var module = objects.getObjectByCanonicalPath(
                ghidra.trace.model.target.path.KeyPath.parse("Processes[guest].Modules[COM]"));
            var threads = reopened.getThreadManager().getAllThreads();
            var thread = threads.size() == 1 ? threads.iterator().next() : null;
            var stack = thread == null ? null : reopened.getStackManager().getLatestStack(thread, snap);
            var frame = stack == null ? null : stack.getFrame(snap, 0, false);
            if (reopened.getTimeManager().getSnapshot(snap, false) == null || process == null ||
                !Long.valueOf(held.load()).equals(value(process, snap, "LoadIdentity")) ||
                !"UNKNOWN".equals(value(process, snap, "WaitKnowledge")) ||
                !"UNKNOWN".equals(value(process, snap, "WaitOperation")) || value(process, snap, "WaitResult") != null ||
                thread == null || !thread.getObject().getCanonicalPath().toString().equals("Processes[guest].Threads[cpu0]") ||
                thread.getObject().getExecutionState(snap) != TraceExecutionState.STOPPED || frame == null ||
                module == null || !Long.valueOf(load.identity()).equals(value(module, snap, "LoadIdentity")) ||
                !(value(module, snap, "_range") instanceof ghidra.program.model.address.AddressRange range) ||
                !range.getAddressSpace().getName().equals("ram") || range.getMinAddress().getOffset() != load.start() ||
                range.getLength() != load.length() || !range.getMinAddress().equals(frame.getProgramCounter(snap)) ||
                !reopened.getStaticMappingManager().getAllEntries().isEmpty())
                throw new IllegalStateException("wrong persisted initial STOPPED load or unexpected Wait/mapping");
        });
    }

    private void verifyPersisted(java.util.function.Consumer<ghidra.trace.model.Trace> verify) {
        edt();
        var original = Objects.requireNonNull(owned).trace();
        var file = original.getDomainFile();
        if (!disposeIssued || !traceSaveIssued || !owned.connection().isClosed() ||
            !rmi.getAllConnections().isEmpty() || file == null || file.getParent() == null ||
            file.isChanged() || original.getCurrentTransactionInfo() != null)
            throw new IllegalStateException("trace save/disposal not settled");
        if (manager.getOpenTraces().contains(original)) manager.closeTraceNoConfirm(original);
        if (manager.getOpenTraces().contains(original) || !original.isClosed())
            throw new IllegalStateException("original trace still retained");
        var reopened = manager.openTrace(file, ghidra.framework.model.DomainFile.DEFAULT_VERSION);
        if (reopened == null || reopened == original)
            throw new IllegalStateException("no persisted trace reopen");
        try {
            verify.accept(reopened);
        } finally {
            manager.closeTraceNoConfirm(reopened);
        }
        if (manager.getOpenTraces().contains(reopened) || !reopened.isClosed())
            throw new IllegalStateException("reopened trace still retained");
    }

    // Run returned close task off EDT. This is containment, not proof of normal disposal.
    TraceRmiLaunchOffer.LaunchResult reserveClose() {
        edt();
        if (closeIssued || owned == null) throw new IllegalStateException("close not available");
        closeIssued = true;
        return owned;
    }
}
