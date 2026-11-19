/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.List;

/** Local qualification evidence in the guest PID namespace; no FD3 access. */
record NativeProcessReceipt(ProcessIdentity lua, ProcessIdentity child) {
    record ProcessIdentity(long pid, long parent, long startTicks, String executable) {
        static ProcessIdentity read(long pid) throws IOException {
            var proc = Path.of("/proc", Long.toString(pid));
            var stat = Files.readString(proc.resolve("stat"));
            // comm may itself contain spaces and closing parentheses.
            int end = stat.lastIndexOf(") ");
            if (end < 0 || !stat.startsWith(pid + " (")) throw new IOException("invalid process stat");
            var fields = stat.substring(end + 2).strip().split(" +");
            if (fields.length < 20 || fields[0].matches("[ZXx]")) throw new IOException("process not live");
            return new ProcessIdentity(pid, Long.parseLong(fields[1]), Long.parseLong(fields[19]),
                Files.readSymbolicLink(proc.resolve("exe")).toString());
        }

        void require(long expectedParent, String expectedExe, List<String> argv) throws IOException {
            byte[] cmd;
            try (var in = Files.newInputStream(Path.of("/proc", Long.toString(pid), "cmdline"))) {
                cmd = in.readNBytes(4097);
            }
            byte[] expected = (String.join("\0", argv) + "\0").getBytes(StandardCharsets.UTF_8);
            if (parent != expectedParent || startTicks <= 0 || !executable.equals(expectedExe) ||
                cmd.length > 4096 || !Arrays.equals(cmd, expected) || !equals(read(pid)))
                throw new IOException("named process does not match exact live ancestry, executable and argv");
        }
    }

    // The caller must supply the one action-local diagnostic, not grep a shared
    // historical log, and separately observe the actual connection closing.
    void requireNormalDisposal(String message, boolean connectionClosed) throws IOException {
        String exact = "DOSBox disposal: Disposal[hostExited=true, childReport=child_report " +
            child.pid() + " reaped exit 0, forced=false] (child reaped)";
        if (!connectionClosed || !exact.equals(message) ||
            !Files.notExists(Path.of("/proc", Long.toString(lua.pid()))) ||
            !Files.notExists(Path.of("/proc", Long.toString(child.pid()))))
            throw new IOException("exact normal reap/channel closure unconfirmed; no replay");
    }

    static NativeProcessReceipt bind(NativeLoadReceipt load, long jvm, String luaExe,
            List<String> luaArgv, String childExe, List<String> childArgv) throws IOException {
        var lua = ProcessIdentity.read(load.luaPid());
        var child = ProcessIdentity.read(load.childPid());
        lua.require(jvm, luaExe, luaArgv);
        child.require(lua.pid(), childExe, childArgv);
        if (child.startTicks() < lua.startTicks() || !lua.equals(ProcessIdentity.read(lua.pid())) ||
            !child.equals(ProcessIdentity.read(child.pid()))) throw new IOException("owned process identity changed");
        return new NativeProcessReceipt(lua, child);
    }
}
