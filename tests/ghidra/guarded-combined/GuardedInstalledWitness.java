/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicInteger;
import ghidra.app.services.ProgramManager;
import ghidra.program.model.listing.*;
import ghidra.program.model.data.Structure;

/** Combined JVM half. This class is not an admission verifier. */
public final class GuardedInstalledWitness extends CombinedInstalledWitness {
    private static final Path ROOT = Path.of("/tmp/guarded-combined");

    public static void main(String[] args) {
        try { qualify(args); }
        catch (Throwable error) { error.printStackTrace(); System.exit(1); }
    }

    private static void qualify(String[] args) throws Exception {
        if (!Arrays.equals(args, new String[]{"--descriptor", ROOT.resolve("effect-plan.json").toString()}))
            throw new IllegalArgumentException("combined successor descriptor required");
        var phase = new AtomicInteger();
        runCombined(boot(args, a -> verifyEffectDescriptor(a, phase.getAndIncrement())));
    }

    // Interpreter and parser paths never come from unverified JSON.
    private static com.google.gson.JsonObject verifyEffectDescriptor(String[] args, int phase) throws Exception {
        if (phase != 0 && phase != 1) throw new IllegalStateException("descriptor handoff already consumed");
        var builder = new ProcessBuilder(ROOT.resolve("installed/bin/python").toString(), "-IB",
            ROOT.resolve("inputs/effect_admission.py").toString(), phase == 0 ? "--jvm-consume" : "--jvm-recheck", args[1]);
        if (phase == 0) builder.redirectInput(ProcessBuilder.Redirect.INHERIT);
        else builder.redirectInput(new java.io.File("/dev/null"));
        builder.directory(ROOT.toFile());
        builder.environment().clear();
        builder.environment().put("LANG", "C.UTF-8");
        builder.redirectError(ProcessBuilder.Redirect.INHERIT);
        var process = builder.start();
        process.getOutputStream().close();
        try (var in = process.getInputStream()) {
            if (!process.waitFor(30, TimeUnit.SECONDS) || process.exitValue() != 0)
                throw new IllegalStateException("combined descriptor refused");
            var bytes = in.readNBytes(16385);
            if (bytes.length > 16384)
                throw new IllegalStateException("combined descriptor refused");
            return com.google.gson.JsonParser.parseString(new String(bytes, java.nio.charset.StandardCharsets.UTF_8))
                .getAsJsonObject();
        } finally {
            if (process.isAlive()) {
                process.destroyForcibly();
                if (!process.waitFor(10, TimeUnit.SECONDS))
                    throw new IllegalStateException("descriptor verifier reap UNKNOWN; no replay");
            }
        }
    }

    static void runCombined(Owners owners) throws Exception {
        String lua = ROOT.resolve("runtime/bin/lua5.4").toString();
        String entry = ROOT.resolve("runtime/share/dosbox-ghidra/lua/5.4/launch.lua").toString();
        String config = ROOT.resolve("session/host.lua").toString();
        if (!lua.equals(System.getProperty("dosbox.lua")) || !entry.equals(System.getProperty("dosbox.launch.entry")) ||
            !config.equals(System.getProperty("dosbox.launch.config"))) throw new IllegalStateException("wrong launcher properties");
        var nativeReceipts = new GuardedNativeReceipts(ROOT.resolve("receipts/native-load"), List.of(lua, entry, config),
            List.of(ROOT.resolve("runtime/bin/dosbox-x").toString(), "-conf", ROOT.resolve("session/dosbox.conf").toString(),
                "-lua-driver-session", "-lua-driver-program", "C:/TINY.COM"));
        var nativeWitness = edt(() -> new GuardedNativeWitness(debugger));
        routeAnchor("ATTACH", owners.front(), owners.project().getProject(), owners.mcp(), 0, false);
        gate("attach");
        bindClient();
        var initial = fixture;
        long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(150);
        var gatesAdapter = new CombinedGates(gates, deadline, nonce, nativeReceipts,
            new CombinedGates.Witness() {
                public void anchor(String phase) throws Exception {
                    String base = phase.replaceFirst("_(READBACK|CHECKED|CONSUMED)$", "");
                    int count = switch (base) {
                        case "PRE_MARKER", "POST_MARKER" -> 0;
                        case "BEFORE", "AFTER" -> 1;
                        case "DURING" -> 2;
                        default -> throw new IllegalArgumentException(phase);
                    };
                    boolean during = base.equals("DURING");
                    if (during) nativeRoster();
                    routeAnchor(phase, owners.front(), owners.project().getProject(), owners.mcp(), count, during);
                }
                public void awaitRelease(String phase, String binding, long deadline) throws Exception {
                    var verifier = new ProcessBuilder(ROOT.resolve("installed/bin/python").toString(), "-IB",
                        ROOT.resolve("inputs/effect_admission.py").toString(),
                        phase.equals("BEFORE") ? "--jvm-before" : "--jvm-during", nonce);
                    if (phase.equals("DURING")) verifier.command().add(binding);
                    verifier.directory(ROOT.toFile());
                    verifier.environment().clear();
                    verifier.environment().put("LANG", "C.UTF-8");
                    BeforeRelease.await(verifier, deadline);
                }
                public String nativeRoster() throws Exception { return edt(nativeWitness::nativeRoster); }
                public Program readBackReopenedProgram() throws Exception {
                    return edt(() -> fixture = reopened(initial));
                }
            });
        var sequence = new GuardedNativeSequence(nativeWitness, deadline);
        try {
            var facts = sequence.run(initial, nonce, gatesAdapter);
            receipt("GUARDED_SEQUENCE", facts.toString());
        } catch (Exception failure) {
            // Containment only; never retry Dispose or claim a normal reap.
            try {
                var result = edt(nativeWitness::reserveClose);
                if (result.connection() == null || !result.connection().isClosed()) result.close();
            } catch (Exception containment) { failure.addSuppressed(containment); }
            receipt("GUARDED_UNKNOWN", "ordered proof incomplete; named cleanup not established; no replay");
            throw failure;
        }
        gate("client_closed");
        consumeClient(gates, nonce, clientPid, clientStart);
        closeOwned(owners.project(), owners.front(), owners.mcp());
    }

    private static Program reopened(Program initial) throws Exception {
        var manager = debugger.getService(ProgramManager.class);
        var programs = manager.getAllOpenPrograms();
        if (!initial.isClosed() || programs.length != 1) throw new IllegalStateException("original fixture not closed or roster not exclusive");
        var program = programs[0];
        var start = program.getMinAddress();
        var first = program.getListing().getInstructionAt(start);
        var second = program.getListing().getInstructionAt(start.add(3));
        var fn = program.getFunctionManager().getFunctionAt(start);
        var type = program.getDataTypeManager().getDataType("/OwnedPair");
        byte[] bytes = new byte[5];
        if (program == initial || program.isClosed() || program.isChanged() || program.getCurrentTransactionInfo() != null ||
            !ghidra.program.util.GhidraProgramUtilities.isAnalyzed(program) ||
            !"/routing.com".equals(program.getDomainFile().getPathname()) ||
            program.getMemory().getBytes(start, bytes) != 5 || !"b83412ebfe".equals(HexFormat.of().formatHex(bytes)) ||
            !Objects.equals("Owned write " + nonce, program.getListing().getComment(CommentType.PLATE, start)) ||
            first == null || first.getLength() != 3 || !"MOV".equalsIgnoreCase(first.getMnemonicString()) ||
            second == null || second.getLength() != 2 || !"JMP".equalsIgnoreCase(second.getMnemonicString()) ||
            fn == null || !"owned_entry".equals(fn.getName()) || !(type instanceof Structure pair) ||
            pair.getNumDefinedComponents() != 2 || !"value".equals(pair.getDefinedComponents()[0].getFieldName()) ||
            !"flag".equals(pair.getDefinedComponents()[1].getFieldName()))
            throw new IllegalStateException("distinct reopened fixture semantics not established");
        receipt("STATIC_REOPENED", "/routing.com distinct clean Program; bytes/MOV/JMP/function/structure/plate retained");
        return program;
    }
}
