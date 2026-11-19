/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.util.concurrent.*;

import ghidra.debug.api.target.ActionName;
import ghidra.trace.model.TraceExecutionState;

/** Reviewable one-shot GUI sequence; the surrounding admitted JVM must supply the
 * retained tool, verified load and static Program, DURING gate and teardown. */
final class GuardedNativeSequence {
    private final GuardedNativeWitness witness;
    private final long deadline;
    private boolean used;

    GuardedNativeSequence(GuardedNativeWitness witness, long deadline) {
        this.witness = witness;
        this.deadline = deadline;
    }

    private <T> T gui(Callable<T> call) throws Exception {
        var submitted = new FutureTask<>(call);
        if (remaining() <= 0) throw new TimeoutException("GUI budget expired before queueing");
        javax.swing.SwingUtilities.invokeLater(submitted);
        try {
            return await(submitted);
        } catch (TimeoutException e) {
            // Prevent dispatch if the EDT has not taken the task; a started task
            // remains uncertain. Never interrupt the EDT or rerun the task.
            submitted.cancel(false);
            throw e;
        }
    }

    private long remaining() { return deadline - System.nanoTime(); }

    private <T> T await(Future<T> future) throws Exception {
        return future.get(Math.max(0L, remaining()), TimeUnit.NANOSECONDS);
    }

    private void selectNewer(long previous) throws Exception {
        while (remaining() > 0) {
            var present = gui(witness::settledPresent);
            if (present != null && present > previous) {
                gui(() -> { witness.selectPresent(present); return null; });
                return;
            }
            Thread.sleep(15);
        }
        throw new TimeoutException("no newer settled snapshot; no replay");
    }

    record Facts(long placementSnap, String registration, long removalSnap,
                 GuardedNativeWitness.ExecutionFact step, GuardedNativeWitness.ExecutionFact running,
                 GuardedNativeWitness.ExecutionFact acknowledgement, GuardedNativeWitness.ExecutionFact stop) {}

    /** Owner supplies checked receipts, not extra native requests. The same
     * outer JVM/SDK owner must hold these gates and normal closure. */
    interface Gates {
        void markerAbsentBefore() throws Exception;
        void markerPresentBefore() throws Exception;
        void requireFreshNativeReceipt() throws Exception;
        NativeLoadReceipt bindIndependentOwnerAndLoad(ghidra.debug.api.tracermi.TraceRmiLaunchOffer.LaunchResult result) throws Exception;
        ghidra.program.model.listing.Program staticDuring() throws Exception;
        void releaseDuring(NativeLoadReceipt receipt) throws Exception;
        void checkNativeBinding(String checkpoint, NativeLoadReceipt receipt) throws Exception;
        void armNormalDisposalReceipt() throws Exception;
        void normalOwnerReapAndChannels() throws Exception;
        void nativeAbsentMarkerPresentAfter() throws Exception;
        void markerAbsentAfter() throws Exception;
    }

    // Separate offline-review entry. The current CombinedGates cannot supply
    // this gate; its log and absence checks are not sufficient.
    interface NoMotionGates extends Gates {
        void armIndependentDisposal(NativeLoadReceipt receipt) throws Exception;
        void requireIndependentNormalDisposal() throws Exception;
    }

    Facts run(ghidra.program.model.listing.Program image, String nonce, Gates gates) throws Exception {
        return run(image, nonce, gates, null);
    }

    void runNoMotion(ghidra.program.model.listing.Program image, String nonce, NoMotionGates gates) throws Exception {
        run(image, nonce, java.util.Objects.requireNonNull(gates), gates);
    }

    private Facts run(ghidra.program.model.listing.Program image, String nonce, Gates gates,
            NoMotionGates noMotion) throws Exception {
        if (!nonce.matches("[0-9a-f]{32}")) throw new IllegalArgumentException("invalid qualification nonce");
        if (javax.swing.SwingUtilities.isEventDispatchThread() || used)
            throw new IllegalStateException("require one off-EDT sequence");
        used = true;
        gates.markerAbsentBefore();
        gui(() -> { witness.publishMarker(image.getCompilerSpec(), "owned-" + nonce); return null; });
        gates.markerPresentBefore();
        gates.requireFreshNativeReceipt();
        var launch = await(gui(witness::issueLaunch));
        gui(() -> { witness.bindLaunch(launch); return null; });
        var receipt = java.util.Objects.requireNonNull(gates.bindIndependentOwnerAndLoad(launch));
        var held = gui(() -> {
            witness.verifyInitialLoad(receipt);
            return witness.executionFact();
        });
        // The SDK acknowledgement is sequencing only, never the effect release.
        var reopened = java.util.Objects.requireNonNull(gates.staticDuring());
        gui(() -> { requireHeld(image, reopened, held); return null; });
        gates.releaseDuring(receipt);
        gui(() -> { requireHeld(image, reopened, held); return null; });
        if (noMotion != null && (held.state() != TraceExecutionState.STOPPED ||
            !"UNKNOWN".equals(held.knowledge()) || !"UNKNOWN".equals(held.operation()) || held.result() != null))
            throw new IllegalStateException("initial STOPPED/UNKNOWN Wait required");
        var facts = noMotion == null ? execute(reopened, receipt, gates) : null;
        await(gui(witness::saveOwnedTrace));
        var saved = noMotion == null ? null : gui(witness::savedTraceFile);
        if (noMotion == null) gates.armNormalDisposalReceipt();
        else noMotion.armIndependentDisposal(receipt);
        gates.checkNativeBinding("dispose-before", receipt);
        if (noMotion != null) gui(() -> { requireHeld(image, reopened, held); return null; });
        gui(witness::issueDisposeWithoutSelection);
        if (noMotion == null) {
            // Legacy motion review path; absence is not a normal-disposal proof.
            gates.normalOwnerReapAndChannels();
            gui(() -> { witness.verifyTracePersistence(facts.stop()); return null; });
        } else {
            noMotion.requireIndependentNormalDisposal();
            gui(() -> { witness.verifyInitialTracePersistence(saved, held, receipt); return null; });
        }
        gates.nativeAbsentMarkerPresentAfter();
        gui(() -> { witness.removeMarker(); return null; });
        gates.markerAbsentAfter();
        return facts;
    }

    // No effect is retried after timeout or refusal. Caller owns the independent
    // disposal path. No FD3 commands or extra native consumers here.
    private void requireHeld(ghidra.program.model.listing.Program image,
            ghidra.program.model.listing.Program reopened, GuardedNativeWitness.ExecutionFact held) {
        if (reopened == image || !image.isClosed() || reopened.isClosed() || reopened.isChanged() ||
            reopened.getCurrentTransactionInfo() != null || !held.equals(witness.executionFact()))
            throw new IllegalStateException("distinct reopened Program or held native load changed");
    }

    private Facts execute(ghidra.program.model.listing.Program image, NativeLoadReceipt receipt, Gates gates) throws Exception {
        var initial = gui(witness::executionFact);
        gui(() -> { witness.mapCom(image, receipt.identity()); return null; });
        gates.checkNativeBinding("place-before", receipt);
        await(gui(witness::placeLoopBreakpoint));
        selectNewer(initial.snap());
        var registration = gui(witness::bindBreakpoint);
        var placed = gui(witness::executionFact);
        gates.checkNativeBinding("place-after", receipt);
        gates.checkNativeBinding("remove-before", receipt);
        await(gui(witness::deleteOwnedBreakpoint));
        selectNewer(placed.snap());
        long removed = gui(witness::verifyBreakpointRemoved);
        gates.checkNativeBinding("remove-after", receipt);
        var beforeStep = gui(witness::executionFact);
        gates.checkNativeBinding("step-before", receipt);
        await(gui(() -> witness.issueExecution(ActionName.STEP_INTO)));
        // A RUNNING publication can be visible before terminal consumption. Read
        // until a newer settled STOPPED appears; it must match this operation.
        var step = terminal(beforeStep, "step", "step");
        gui(() -> { witness.requireLoopPC(); return null; });
        gates.checkNativeBinding("step-after", receipt);
        gates.checkNativeBinding("continue-before", receipt);
        await(gui(() -> witness.issueExecution(ActionName.RESUME)));
        selectNewer(step.snap());
        var running = gui(witness::executionFact);
        if (running.load() != step.load() || running.state() != TraceExecutionState.RUNNING ||
            !"UNKNOWN".equals(running.knowledge()) || !"UNKNOWN".equals(running.operation()) ||
            running.result() != null ||
            !"Execution outstanding; native activation unconfirmed".equals(running.description()))
            throw new IllegalStateException("no matching unconfirmed execution publication");
        gates.checkNativeBinding("continue-running", receipt);
        gates.checkNativeBinding("break-before", receipt);
        await(gui(() -> witness.issueExecution(ActionName.INTERRUPT)));
        // Read the historical acknowledgement snap by exact owned reference.
        // The stop may already be visible by the time the future is delivered.
        var ack = gui(() -> witness.breakAcknowledgement(running));
        var stop = terminal(running, "continue", "requested_break");
        gui(() -> { witness.requireLoopPC(); return null; });
        gates.checkNativeBinding("break-and-continue-stop", receipt);
        return new Facts(placed.snap(), registration.toString(), removed, step, running, ack, stop);
    }

    private GuardedNativeWitness.ExecutionFact terminal(GuardedNativeWitness.ExecutionFact before,
            String operation, String cause) throws Exception {
        while (remaining() > 0) {
            Long present = gui(witness::settledPresent);
            if (present != null && present > before.snap()) {
                var stopped = gui(() -> witness.isStoppedPublication(present));
                if (stopped) {
                    gui(() -> { witness.selectPresent(present); return null; });
                    return gui(() -> witness.requireStopAfter(before, operation, cause, null));
                }
            }
            Thread.sleep(15);
        }
        throw new TimeoutException("no matching terminal publication; no replay");
    }
}
