/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.HexFormat;
import java.util.concurrent.TimeUnit;

import ghidra.app.services.DebuggerTargetService;
import ghidra.app.services.DebuggerTraceManagerService;
import ghidra.app.services.DebuggerTraceManagerService.ActivationCause;
import ghidra.debug.api.tracemgr.DebuggerCoordinates;
import ghidra.trace.database.DBTrace;
import ghidra.trace.model.memory.TraceMemoryState;
import ghidra.program.model.address.AddressRangeImpl;

/** Marker-only scenario. Must be called by a separately admitted installed owner. */
final class OwnedMarkerScenario extends CombinedInstalledWitness {
    static final long SNAP = 7, OFFSET = 0x120;

    public static void main(String[] args) {
        try {
            var owners = boot(args);
            runMarker(owners);
            gate("marker_client_closed");
            consumeClient(gates, nonce, clientPid, clientStart);
            closeOwned(owners.project(), owners.front(), owners.mcp());
        } catch (Exception e) {
            e.printStackTrace();
            System.exit(1); // failure is not credited as normal closure
        }
    }

    static void runMarker(Owners owners) throws Exception {
        var manager = debugger.getService(DebuggerTraceManagerService.class);
        var targets = debugger.getService(DebuggerTargetService.class);
        var project = owners.project().getProject();
        routeAnchor("MARKER_ATTACH", owners.front(), project, owners.mcp(), 0, false);
        gate("marker_attach");
        bindClient();
        if (!nonce.matches("[a-f0-9]{32}")) throw new IllegalStateException("wrong marker nonce");
        byte[] expected = HexFormat.of().parseHex(nonce);
        Object witness = new Object();
        var trace = edt(() -> {
            requireNoTarget(targets);
            var exact = new DBTrace("owned-" + nonce, fixture.getCompilerSpec(), witness);
            var start = exact.getBaseAddressFactory().getDefaultAddressSpace().getAddress(OFFSET);
            try (var tx = exact.openTransaction("owned retained marker")) {
                exact.getTimeManager().getSnapshot(SNAP, true).setDescription("owned sentinel");
                var memory = exact.getMemoryManager();
                if (memory.putBytes(SNAP, start, ByteBuffer.wrap(expected)) != expected.length)
                    throw new IllegalStateException("short marker write");
                memory.setState(SNAP, new AddressRangeImpl(start, start.add(expected.length - 1)), TraceMemoryState.KNOWN);
            }
            if (!start.equals(exact.getBaseAddressFactory().getAddress(start.toString())))
                throw new IllegalStateException("marker address does not round trip");
            receipt("MARKER_ADDRESS", start.toString());
            manager.openTrace(exact);
            if (manager.getCurrentTrace() != null || manager.getOpenTraces().size() != 1 ||
                !manager.getOpenTraces().contains(exact)) throw new IllegalStateException("not an inactive marker");
            return exact;
        });
        routeAnchor("MARKER_INACTIVE", owners.front(), project, owners.mcp(), 1, false);
        gate("marker_inactive");
        var activated = edt(() -> manager.activateAndNotify(DebuggerCoordinates.NOWHERE.trace(trace).snap(SNAP),
            ActivationCause.USER));
        activated.get(10, TimeUnit.SECONDS);
        edt(() -> {
            requireNoTarget(targets);
            var current = manager.getCurrent();
            var start = trace.getBaseAddressFactory().getDefaultAddressSpace().getAddress(OFFSET);
            var readback = ByteBuffer.allocate(expected.length);
            if (current.getTrace() != trace || current.getSnap() != SNAP || current.getTarget() != null ||
                trace.getMemoryManager().getBytes(SNAP, start, readback) != expected.length ||
                !Arrays.equals(expected, readback.array())) throw new IllegalStateException("wrong retained coordinates or bytes");
            for (int i = 0; i < expected.length; i++) {
                if (trace.getMemoryManager().getState(SNAP, start.add(i)) != TraceMemoryState.KNOWN)
                    throw new IllegalStateException("marker byte not KNOWN");
            }
            return null;
        });
        routeAnchor("MARKER_ACTIVE", owners.front(), project, owners.mcp(), 1, true);
        gate("marker_active");
        edt(() -> {
            requireNoTarget(targets);
            if (manager.getCurrentTrace() != trace || manager.getOpenTraces().size() != 1 ||
                !manager.getOpenTraces().contains(trace)) throw new IllegalStateException("marker owner changed");
            manager.closeTrace(trace);
            if (manager.getOpenTraces().contains(trace) || manager.getCurrentTrace() == trace)
                throw new IllegalStateException("marker close not established; no replay");
            trace.release(witness);
            if (!trace.isClosed()) throw new IllegalStateException("marker consumer remains");
            return null;
        });
        routeAnchor("MARKER_CLOSED", owners.front(), project, owners.mcp(), 0, false);
        gate("marker_closed");
    }

    private static void requireNoTarget(DebuggerTargetService targets) {
        if (targets == null || !targets.getPublishedTargets().isEmpty())
            throw new IllegalStateException("marker scenario requires no targets");
    }
}
