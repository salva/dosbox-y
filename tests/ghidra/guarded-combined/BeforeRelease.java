/* SPDX-License-Identifier: GPL-2.0-or-later */
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;

/** Runs the fixed BEFORE verifier with only the JVM's inherited input socket. */
final class BeforeRelease {
    static void await(ProcessBuilder verifier, long deadline) throws Exception {
        long remaining = deadline - System.nanoTime();
        long millis = TimeUnit.NANOSECONDS.toMillis(remaining);
        if (millis <= 0 || millis > 150_000) throw new TimeoutException("BEFORE release deadline");
        verifier.command().add(Long.toString(millis));
        verifier.redirectInput(ProcessBuilder.Redirect.INHERIT);
        verifier.redirectOutput(ProcessBuilder.Redirect.DISCARD);
        verifier.redirectError(ProcessBuilder.Redirect.INHERIT);
        var process = verifier.start();
        try {
            remaining = deadline - System.nanoTime();
            if (remaining <= 0 || !process.waitFor(remaining, TimeUnit.NANOSECONDS) || process.exitValue() != 0)
                throw new IllegalStateException("BEFORE release refused; no replay");
        } finally {
            if (process.isAlive()) {
                process.destroyForcibly();
                if (!process.waitFor(10, TimeUnit.SECONDS))
                    throw new IllegalStateException("BEFORE verifier reap UNKNOWN; no replay");
            }
        }
    }
}
