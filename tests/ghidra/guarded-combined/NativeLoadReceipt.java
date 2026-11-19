/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.attribute.PosixFileAttributes;
import java.nio.file.attribute.PosixFilePermissions;
import java.util.regex.Pattern;

/** Diagnostic evidence only. The outer supervisor must bind both identities to
 * live ancestry/start/exe/argv and later to the existing terminal reap report. */
record NativeLoadReceipt(long luaPid, long childPid, long identity, int psp,
                         int cs, int ip, long start, long length) {
    private static final int MAX = 128;
    private static final String UNSIGNED = " (0|[1-9][0-9]{0,15})";
    private static final Pattern ROW = Pattern.compile("dosbox-com-load-v1" + UNSIGNED.repeat(8) + "\n");

    static NativeLoadReceipt read(Path path) throws IOException {
        // Fresh private directory, with the sole writer already past projection
        // and the exact launch result bound. No concurrent untrusted writers.
        var attrs = Files.readAttributes(path, PosixFileAttributes.class, LinkOption.NOFOLLOW_LINKS);
        if (!attrs.isRegularFile() || attrs.size() == 0 || attrs.size() > MAX ||
            !attrs.permissions().equals(PosixFilePermissions.fromString("rw-------")))
            throw new IOException("invalid qualification receipt file");
        try (var input = Files.newInputStream(path, LinkOption.NOFOLLOW_LINKS)) {
            var bytes = input.readNBytes(MAX + 1);
            if (bytes.length != attrs.size()) throw new IOException("qualification receipt size changed");
            return parse(new String(bytes, StandardCharsets.US_ASCII));
        }
    }

    static NativeLoadReceipt parse(String text) throws IOException {
        var m = ROW.matcher(text);
        if (text.length() > MAX || !m.matches()) throw new IOException("invalid qualification receipt row");
        long[] n = new long[8];
        for (int i = 0; i < n.length; i++) n[i] = Long.parseLong(m.group(i + 1));
        if (n[0] < 1 || n[0] > Integer.MAX_VALUE || n[1] < 1 || n[1] > Integer.MAX_VALUE || n[0] == n[1] ||
            n[2] < 1 || n[2] > 9007199254740991L || n[3] < 1 || n[3] > 65535 ||
            n[4] != n[3] || n[5] != 256 || n[6] != n[4] * 16 + n[5] || n[7] != 5 || n[6] + n[7] > 1048576)
            throw new IOException("receipt does not describe the owned five-byte COM entry");
        return new NativeLoadReceipt(n[0], n[1], n[2], (int)n[3], (int)n[4], (int)n[5], n[6], n[7]);
    }
}
