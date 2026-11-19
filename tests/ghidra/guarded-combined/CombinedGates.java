/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.concurrent.TimeoutException;
import ghidra.debug.api.tracermi.TraceRmiLaunchOffer.LaunchResult;
import ghidra.program.model.listing.Program;

/** JVM half of the combined gate protocol. A single SDK client supplies the
 * replies in the fresh supervisor-owned directory after semantic validation.
 * The outer witness supplies its retained route anchor and Program readback. */
final class CombinedGates implements GuardedNativeSequence.Gates {
    interface Witness {
        void anchor(String phase) throws Exception;
        void awaitBeforeRelease(long deadline) throws Exception;
        String nativeRoster() throws Exception;
        Program readBackReopenedProgram() throws Exception;
    }

    private final Path gates, log;
    private final long deadline;
    private final String nonce;
    private final GuardedNativeReceipts nativeReceipts;
    private final Witness witness;

    CombinedGates(Path gates, long deadline, String nonce, GuardedNativeReceipts nativeReceipts, Witness witness) {
        if (!nonce.matches("[0-9a-f]{32}")) throw new IllegalArgumentException("invalid qualification nonce");
        this.gates = gates;
        this.log = gates.resolve("application.log");
        this.deadline = deadline;
        this.nonce = nonce;
        this.nativeReceipts = nativeReceipts;
        this.witness = witness;
    }

    private void exchange(String phase, String facts) throws Exception {
        if (javax.swing.SwingUtilities.isEventDispatchThread()) throw new IllegalStateException("off EDT only");
        requireNotAborted(phase);
        witness.anchor(phase);
        if (System.nanoTime() - deadline >= 0) throw new TimeoutException(phase + " budget expired before publication");
        Path response = gates.resolve(phase + ".go");
        if (!Files.notExists(response, LinkOption.NOFOLLOW_LINKS)) throw new IOException("stale " + phase + " permit");
        Path pending = gates.resolve(phase + ".facts");
        Files.writeString(pending, nonce + "\n" + facts,
            StandardOpenOption.CREATE_NEW, StandardOpenOption.WRITE);
        Files.createLink(gates.resolve(phase + ".ready"), pending);
        if (phase.equals("BEFORE")) {
            witness.awaitBeforeRelease(deadline);
            if (System.nanoTime() - deadline >= 0) throw new TimeoutException("BEFORE release expired; no replay");
            witness.anchor("BEFORE_READBACK");
            requireNotAborted(phase);
            return;
        }
        while (System.nanoTime() - deadline < 0) {
            requireNotAborted(phase);
            if (!Files.notExists(response, LinkOption.NOFOLLOW_LINKS)) {
                try (var in = Files.newInputStream(response, LinkOption.NOFOLLOW_LINKS)) {
                    byte[] expected = (nonce + " " + phase + "\n").getBytes(java.nio.charset.StandardCharsets.US_ASCII);
                    if (!java.util.Arrays.equals(expected, in.readNBytes(expected.length + 1)))
                        throw new IOException("wrong " + phase + " permit");
                }
                witness.anchor(phase + "_READBACK");
                requireNotAborted(phase);
                return;
            }
            Thread.sleep(25);
        }
        throw new TimeoutException(phase + " receipt missing; no replay");
    }

    @Override public void markerAbsentBefore() throws Exception { exchange("PRE_MARKER", ""); }
    @Override public void markerPresentBefore() throws Exception { exchange("BEFORE", ""); }
    private void requireNotAborted(String phase) throws IOException {
        if (!Files.notExists(gates.resolve("scenario.abort"), LinkOption.NOFOLLOW_LINKS))
            throw new IOException("supervisor aborted " + phase + "; no replay");
    }

    @Override public void requireFreshNativeReceipt() throws Exception {
        requireNotAborted("launch");
        nativeReceipts.requireFresh();
    }
    @Override public NativeLoadReceipt bindIndependentOwnerAndLoad(LaunchResult result) throws IOException {
        var receipt = nativeReceipts.bind(result);
        var address = (java.net.InetSocketAddress)result.acceptor().getAddress();
        Files.writeString(gates.resolve("NATIVE_OWNER.receipt"),
            receipt.luaPid() + " " + receipt.childPid() + " " + address.getPort() + "\n",
            StandardOpenOption.CREATE_NEW);
        return receipt;
    }
    @Override public Program staticDuring() throws Exception {
        exchange("DURING", witness.nativeRoster());
        return witness.readBackReopenedProgram();
    }
    @Override public void armNormalDisposalReceipt() throws IOException { nativeReceipts.armTerminalCheck(log); }
    @Override public void normalOwnerReapAndChannels() throws Exception { nativeReceipts.awaitTerminal(log, deadline); }
    @Override public void nativeAbsentMarkerPresentAfter() throws Exception { exchange("AFTER", ""); }
    @Override public void markerAbsentAfter() throws Exception { exchange("POST_MARKER", ""); }
}
