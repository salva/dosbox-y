/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.attribute.PosixFilePermissions;

final class CheckNativeLoadReceipt {
    private static final String GOOD = "dosbox-com-load-v1 123 42 7 2048 2048 256 33024 5\n";
    interface Probe { void run() throws IOException; }
    static void refuses(Probe probe) throws IOException {
        try { probe.run(); }
        catch (IOException expected) { return; }
        throw new AssertionError("accepted invalid diagnostic");
    }
    public static void main(String[] args) throws IOException {
        Path dir = Path.of(args[0]); // supplied private, empty test scratch directory
        Path file = dir.resolve("receipt"), symlink = dir.resolve("symlink");
        refuses(() -> NativeLoadReceipt.read(file));
        Files.createFile(file, PosixFilePermissions.asFileAttribute(PosixFilePermissions.fromString("rw-------")));
        Files.writeString(file, GOOD);
        if (!NativeLoadReceipt.read(file).equals(new NativeLoadReceipt(123,42,7,2048,2048,256,33024,5)))
            throw new AssertionError("wrong parsed evidence");
        Files.createSymbolicLink(symlink, file);
        refuses(() -> NativeLoadReceipt.read(symlink));
        Files.setPosixFilePermissions(file, PosixFilePermissions.fromString("rw-r--r--"));
        refuses(() -> NativeLoadReceipt.read(file));
        for (String invalid : new String[]{GOOD + GOOD, GOOD.strip(), GOOD.replace(" 42 ", " 123 "),
            GOOD.replace("33024", "33025"), GOOD.replace("256", "257"), GOOD.replace(" 5\n", " 6\n"),
            GOOD.replace("7 2048", "0 2048"), GOOD.replace("123", "9".repeat(30))})
            refuses(() -> NativeLoadReceipt.parse(invalid));
        String msg = "DOSBox disposal: Disposal[hostExited=true, childReport=child_report 42 reaped exit 0, forced=false] (child reaped)";
        String log = "2026-11-19 01:00:00 INFO  (DosboxTraceRmiLaunchOpinion$Offer$1) " + msg + "  \n";
        if (!GuardedNativeReceipts.disposalMessages(log).equals(java.util.List.of(msg)) ||
            !GuardedNativeReceipts.disposalMessages(log.stripTrailing()).isEmpty() ||
            !GuardedNativeReceipts.disposalMessages(log.replace("$Offer$1", "$Offer$2")).isEmpty() ||
            GuardedNativeReceipts.disposalMessages(log + log).size() != 2)
            throw new AssertionError("wrong disposal line selection");
        System.out.println("PASS receipt reader: exact row and reject controls; disposal line selection");
    }
}
