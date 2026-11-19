/* SPDX-License-Identifier: GPL-2.0-or-later */
import ghidra.debug.api.tracermi.TraceRmiLaunchOffer.LaunchResult;
import java.io.IOException;
import java.net.InetSocketAddress;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Objects;

/** Native portion of the combined Gates. Does not start or dispose anything. */
final class GuardedNativeReceipts {
    private final Path receiptPath;
    private final List<String> luaPrefix, childArgv;
    private LaunchResult result;
    private NativeProcessReceipt processes;
    private boolean freshChecked;
    private boolean terminalChecked;
    private long disposalLogOffset = -1;

    GuardedNativeReceipts(Path receiptPath, List<String> luaPrefix, List<String> childArgv) {
        this.receiptPath = Objects.requireNonNull(receiptPath);
        this.luaPrefix = List.copyOf(luaPrefix);
        this.childArgv = List.copyOf(childArgv);
        if (this.luaPrefix.size() != 3 || this.childArgv.isEmpty() ||
            !receiptPath.isAbsolute() || !Path.of(this.luaPrefix.getFirst()).isAbsolute() ||
            !Path.of(this.childArgv.getFirst()).isAbsolute()) throw new IllegalArgumentException("exact guest paths required");
    }

    void requireFresh() throws IOException {
        if (freshChecked) throw new IllegalStateException("one prelaunch check only");
        var parent = java.nio.file.Files.readAttributes(receiptPath.getParent(),
            java.nio.file.attribute.PosixFileAttributes.class, java.nio.file.LinkOption.NOFOLLOW_LINKS);
        if (!parent.isDirectory() || !parent.permissions().equals(
            java.nio.file.attribute.PosixFilePermissions.fromString("rwx------")) ||
            !java.nio.file.Files.notExists(receiptPath, java.nio.file.LinkOption.NOFOLLOW_LINKS))
            throw new IOException("qualification sink must be absent in a private directory");
        freshChecked = true;
    }

    NativeLoadReceipt bind(LaunchResult launch) throws IOException {
        if (!freshChecked || result != null) throw new IllegalStateException("one result after freshness check");
        result = Objects.requireNonNull(launch);
        if (launch.exception() != null || launch.connection() == null || launch.connection().isClosed() ||
            launch.acceptor() == null || !(launch.acceptor().getAddress() instanceof InetSocketAddress local) ||
            !"127.0.0.1".equals(local.getAddress().getHostAddress()) || local.getPort() < 1)
            throw new IOException("no exact loopback launch endpoint");
        var load = NativeLoadReceipt.read(receiptPath);
        var luaArgv = new ArrayList<>(luaPrefix);
        luaArgv.add("127.0.0.1");
        luaArgv.add(Integer.toString(local.getPort()));
        processes = NativeProcessReceipt.bind(load, ProcessHandle.current().pid(), luaPrefix.getFirst(), luaArgv,
            childArgv.getFirst(), childArgv);
        return load;
    }

    String heldBinding(NativeLoadReceipt load) throws IOException {
        if (processes == null || result.connection().isClosed() || !load.equals(NativeLoadReceipt.read(receiptPath)))
            throw new IOException("held load receipt changed");
        var lua = processes.lua();
        var child = processes.child();
        var address = (InetSocketAddress)result.acceptor().getAddress();
        var luaArgv = new ArrayList<>(luaPrefix);
        luaArgv.add("127.0.0.1");
        luaArgv.add(Integer.toString(address.getPort()));
        lua.require(ProcessHandle.current().pid(), luaPrefix.getFirst(), luaArgv);
        child.require(lua.pid(), childArgv.getFirst(), childArgv);
        return lua.pid() + " " + child.pid() + " " + address.getPort() + " " +
            lua.startTicks() + " " + child.startTicks() + " " + load.identity() + " " +
            load.psp() + " " + load.cs() + " " + load.ip() + " " + load.start() + " " + load.length();
    }

    Path fd3Link() throws IOException {
        if (processes == null) throw new IOException("no bound native process");
        Path link = java.nio.file.Files.readSymbolicLink(Path.of("/proc", Long.toString(processes.child().pid()), "fd", "3"));
        if (!link.toString().matches("socket:\\[[1-9][0-9]*\\]"))
            throw new IOException("bound child FD3 is not a socket");
        return link;
    }

    void armTerminalCheck(Path log) throws IOException {
        if (processes == null || disposalLogOffset >= 0) throw new IllegalStateException("one disposal window only");
        var attrs = attributes(log);
        logKey = Objects.requireNonNull(attrs.fileKey(), "missing application log identity");
        disposalLogOffset = attrs.size();
    }

    private Object logKey;
    private static java.nio.file.attribute.BasicFileAttributes attributes(Path log) throws IOException {
        var attrs = java.nio.file.Files.readAttributes(log, java.nio.file.attribute.BasicFileAttributes.class,
            java.nio.file.LinkOption.NOFOLLOW_LINKS);
        if (!attrs.isRegularFile()) throw new IOException("not the private application log");
        return attrs;
    }

    private static final java.util.regex.Pattern DISPOSAL_LINE = java.util.regex.Pattern.compile(
        "[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2} INFO +" +
        "\\(DosboxTraceRmiLaunchOpinion\\$Offer\\$1\\) (DOSBox disposal: .{1,192})");

    static List<String> disposalMessages(String text) {
        return text.substring(0, text.lastIndexOf('\n') + 1).lines()
            .map(line -> DISPOSAL_LINE.matcher(line.stripTrailing())).filter(java.util.regex.Matcher::matches)
            .map(matcher -> matcher.group(1)).toList();
    }

    // Off EDT, after dispatch of the one exact action. Do not export the log.
    void awaitTerminal(Path log, long deadline) throws Exception {
        if (terminalChecked || disposalLogOffset < 0) throw new IllegalStateException("no fresh disposal window");
        terminalChecked = true;
        while (System.nanoTime() - deadline < 0) {
            var attrs = attributes(log);
            long size = attrs.size() - disposalLogOffset;
            if (!logKey.equals(attrs.fileKey()) || size < 0 || size > 65536)
                throw new IOException("disposal log replaced, truncated or oversized");
            var bytes = java.nio.ByteBuffer.allocate((int)size);
            try (var channel = java.nio.file.Files.newByteChannel(log, java.nio.file.LinkOption.NOFOLLOW_LINKS)) {
                channel.position(disposalLogOffset);
                while (bytes.hasRemaining() && channel.read(bytes) >= 0) { }
            }
            if (bytes.hasRemaining() || !logKey.equals(attributes(log).fileKey()))
                throw new IOException("disposal log changed during read");
            var text = new String(bytes.array(), java.nio.charset.StandardCharsets.UTF_8);
            var messages = disposalMessages(text);
            if (messages.size() > 1) throw new IOException("ambiguous Dispose diagnostic");
            if (messages.size() == 1 && result.connection().isClosed()) {
                processes.requireNormalDisposal(messages.getFirst(), true);
                return;
            }
            Thread.sleep(25);
        }
        throw new java.util.concurrent.TimeoutException("exact Dispose and connection closure unconfirmed; no replay");
    }
}
