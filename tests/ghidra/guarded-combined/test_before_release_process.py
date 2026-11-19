"""Run only harmless Java/Python children on a fresh anonymous socketpair.

Recipe: python3 -B test_before_release_process.py /absolute/jdk/bin/java /new/output
Uses a host fixture in lieu of guest PID 1; no installed application is opened.
"""
from pathlib import Path
import os
import socket
import subprocess
import sys
import time
import unittest

import effect_admission as a


JAVA = '''
public final class InertBefore {
    public static void main(String[] args) throws Exception {
        var verify = new ProcessBuilder(args[0], "-B", args[1], "startup")
            .redirectInput(ProcessBuilder.Redirect.INHERIT).redirectError(ProcessBuilder.Redirect.INHERIT);
        var first = verify.start();
        if (!first.waitFor(4, java.util.concurrent.TimeUnit.SECONDS) || first.exitValue() != 0) {
            first.destroyForcibly();
            throw new IllegalStateException("startup refused");
        }
        System.out.println("startup accepted");
        BeforeRelease.await(new ProcessBuilder(args[0], "-B", args[1], "before"),
            System.nanoTime() + java.util.concurrent.TimeUnit.MILLISECONDS.toNanos(Long.parseLong(args[2])));
        BeforeRelease.await(new ProcessBuilder(args[0], "-B", args[1], "during"),
            System.nanoTime() + java.util.concurrent.TimeUnit.MILLISECONDS.toNanos(Long.parseLong(args[2])));
        System.out.println("inert release accepted");
        // A second reader cannot obtain another matching packet.
        try {
            BeforeRelease.await(new ProcessBuilder(args[0], "-B", args[1], "during"),
                System.nanoTime() + java.util.concurrent.TimeUnit.SECONDS.toNanos(2));
        } catch (IllegalStateException expected) {
            System.out.println("duplicate consumption refused");
            return;
        }
        throw new AssertionError("unexpected duplicate release");
    }
}
'''
HELPER = '''
import os, socket, sys
sys.path.insert(0, SOURCE)
import effect_admission as a
real = a.lineage
# Host test supervisor is not PID 1. Preserve all actual PID/start checks.
a.lineage = lambda pid: dict(real(pid), parent=0) if pid == SUPERVISOR else real(pid)
a.c.UID = os.getuid()
if sys.argv[1] == 'startup':
    owner = a.lineage(os.getppid())
    with socket.socket(fileno=0) as sock:
        a.consume_handoff(sock, owner, a.lineage(owner['parent']), 'c'*64, 'b'*64)
else:
    a.consume_release(sys.argv[1].upper(), 'a'*32, int(sys.argv[2]), BINDING if sys.argv[1] == 'during' else '')
'''


class InertRelease(unittest.TestCase):
    def test_process_cases(self):
        a.c.UID = os.getuid()  # host fixture, not the restricted guest identity
        src = Path(__file__).resolve().parent
        helper = out / 'inert_verifier.py'
        binding = '101 102 103 104 105 106 4096 4096 256 65792 5'
        helper.write_text(f'SOURCE = {str(src)!r}\nSUPERVISOR = {os.getpid()}\nBINDING = {binding!r}\n' + HELPER)
        main = out / 'InertBefore.java'
        main.write_text(JAVA)
        subprocess.run([java.with_name('javac'), '-d', out, main, src/'BeforeRelease.java'], check=True, timeout=15)
        before = a.release_frame('BEFORE', 'a'*32)
        expected = a.release_frame('DURING', 'a'*32, binding)
        for mode, release, eof in [
            ('exact', expected, True), ('missing_with_go', b'', True),
            ('wrong_nonce', a.release_frame('DURING', 'b'*32, binding), True),
            ('swapped_load', a.release_frame('DURING', 'a'*32, binding.replace(' 106 ', ' 107 ')), True),
            ('swapped_phase', before, True), ('duplicate', expected, True),
            ('uncertain_close', expected, False), ('no_eof', expected, False),
            ('wrong_writer', expected, True), ('bad_before', b'', True),
        ]:
            with self.subTest(mode=mode):
                case = out / mode
                case.mkdir()
                if mode == 'missing_with_go':
                    (case / 'DURING.go').write_text('a'*32 + ' DURING\n')
                writer, reader = socket.socketpair(type=socket.SOCK_SEQPACKET)
                for endpoint in (writer, reader):
                    endpoint.setsockopt(socket.SOL_SOCKET, socket.SO_PASSCRED, 1)
                with writer, reader, (case/'stderr').open('wb') as err:
                    j = subprocess.Popen([java, '-cp', out, 'InertBefore', sys.executable, helper,
                                          '600' if not eof else '5000'],
                                         cwd=case, stdin=reader, stdout=subprocess.PIPE, stderr=err)
                    reader.close()
                    try:
                        own = a.lineage(os.getpid())
                        child = a.lineage(j.pid)
                        writer.settimeout(2)
                        a.send_packet(writer, f"{'b'*64} {'c'*64} {own['pid']} {own['start_ticks']} {j.pid} {child['start_ticks']}\n".encode())
                        if mode != 'bad_before':
                            a.send_packet(writer, before)
                            self.assertGreater(a.consume_packet(writer, b'checked ' + expected,
                                                               time.monotonic() + 3), 0)
                        if mode == 'wrong_writer':
                            subprocess.run([sys.executable, '-c',
                                'import socket,sys; socket.socket(fileno=int(sys.argv[1])).send(bytes.fromhex(sys.argv[2]))',
                                str(writer.fileno()), release.hex()], pass_fds=(writer.fileno(),), check=True, timeout=2)
                        elif release:
                            a.send_packet(writer, release)
                        if mode == 'duplicate':
                            a.send_packet(writer, release)
                        elif mode in ('exact', 'no_eof'):
                            a.send_packet(writer, b'commit ' + release)
                        if mode == 'uncertain_close':
                            writer.close()
                        elif eof:
                            writer.shutdown(socket.SHUT_WR)
                        stdout, _ = j.communicate(timeout=12)
                    finally:
                        if j.poll() is None:
                            j.kill()
                            j.communicate(timeout=5)
                (case/'stdout').write_bytes(stdout)
                self.assertIn(b'startup accepted\n', stdout)
                if mode == 'exact':
                    self.assertEqual(j.returncode, 0)
                    self.assertIn(b'inert release accepted\nduplicate consumption refused\n', stdout)
                else:
                    self.assertNotEqual(j.returncode, 0)
                    self.assertNotIn(b'inert release accepted', stdout)
                print(f'{mode}: child_wait={j.returncode}', flush=True)


if __name__ == '__main__':
    java, out = map(Path, sys.argv[1:])
    if not java.is_absolute() or not out.is_absolute():
        raise ValueError('use absolute Java and fresh output paths')
    out.mkdir()
    unittest.main(argv=[sys.argv[0]])
