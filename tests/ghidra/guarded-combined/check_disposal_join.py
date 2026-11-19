#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Inert diagnostics only: no target process or control channel is contacted."""
from dataclasses import replace
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
from unittest.mock import patch

import disposal_join as d


with tempfile.TemporaryDirectory(prefix='join.', dir=sys.argv[1]) as temp:
    old = Path.cwd()
    os.chdir(temp)  # keep test UNIX pathname below the kernel limit
    try:
        host = d.owner(os.getpid())
        child = replace(host, pid=host.pid + 1, parent=host.pid)
        report = f'child_report {child.pid} reaped exit 0'
        good = (f'teardown-v1 {host.pid} {child.pid} stdin-eof matched-success 7 '
                f'not-attempted not-attempted false - true true returned-success owner-pid-match '
                f'reaped {child.pid} exit 0').encode()
        wrong_cred = replace(host, uid=host.uid + 1)
        with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as sender:
            for index, (expected, packets, want) in enumerate([
                (host, [good], good), (host, [], None), (host, [good, good], None),
                (wrong_cred, [good], None), (host, [b'x' * 513], None),
            ]):
                name = f'receipt-{index}'
                collector = d.ReceiptSocket(name)
                for p in packets:
                    sender.sendto(p, name)
                assert collector.take(expected) == want
                assert collector.take(expected) is None
        os.mkdir('public', 0o755)
        try:
            d.ReceiptSocket('public/receipt')
        except ValueError:
            pass
        else:
            raise AssertionError('unprotected path accepted')
        collector = d.ReceiptSocket('other-pid')
        subprocess.run([sys.executable, '-c',
            'import socket; s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM); s.sendto(b"x", "other-pid")'],
            check=True, timeout=3)
        assert collector.take(host) is None  # same UID/GID but different kernel PID
        assert d.joined_close(good, host, child, host, report) == (7, True)
        assert d.joined_close(good.replace(b'false - true', b'false - -'), host, child, host, report) == (7, False)
        for original, wrong in [(b'stdin-eof', b'stdin-byte'), (b'matched-success', b'enqueued-no-matched-result'),
                                (b'not-attempted', b'returned-success'), (b'false -', b'false true'),
                                (b'exit 0', b'signal 9'), (b' 7 ', b' 0 ')]:
            assert d.joined_close(good.replace(original, wrong, 1), host, child, host, report) is None
        assert d.joined_close(good + b'\n', host, child, host, report) is None
        assert d.joined_close(good, host, child, replace(host, start=host.start + 1), report) is None
        assert d.joined_close(good, host, replace(child, parent=9), host, report) is None
        assert d.joined_close(good, host, replace(child, namespace='pid:[9]'), host, report) is None
        assert d.joined_close(good, host, child, host, report + ' ') is None

        jvm = replace(host, pid=host.pid - 1, start=host.start - 1)
        h = replace(host, parent=jvm.pid)
        fs = {jvm.pid: {'5': 'pipe:[1]', '6': 'pipe:[2]', '7': 'pipe:[3]', '8': 'socket:[22]'},
              h.pid: {'0': 'pipe:[1]', '1': 'pipe:[2]', '2': 'pipe:[3]', '4': 'socket:[12]', '5': 'socket:[23]'},
              child.pid: {'3': 'socket:[11]'}}
        args = (jvm.pid, h.pid, child.pid, 1270, lambda: fs, lambda: {})
        ids = {i.pid: i for i in (jvm, h, child)}
        with patch.object(d, 'owner', ids.__getitem__), \
                patch.object(d, 'unix_pair', return_value={'inodes': [11, 12], 'cookies': [[1, 0], [2, 0]]}), \
                patch.object(d, 'rmi_pair', return_value={'inodes': [22, 23], 'fds': ['8', '5']}):
            captured = d.held(*args)
            assert captured.pipes[0] == ('pipe:[1]', '0', '5') and captured.managed[2] == '4'
            fs[child.pid]['9'] = 'pipe:[1]'
            try:
                d.held(*args)
            except ValueError:
                pass
            else:
                raise AssertionError('shared stdin pipe accepted')
        import_packet = good.replace(f' {host.pid} '.encode(), f' {h.pid} '.encode(), 1)
        assert d.terminal_status(import_packet, captured, captured, h, report) == ('UNKNOWN', (7, True))
        assert d.terminal_status(import_packet, captured, replace(captured, pipes=()), h, report) == ('UNKNOWN', None)
    finally:
        os.chdir(old)
print('PASS one-shot private intake; credentials, truncation, conflicts, lineage and shared pipe discriminators; closure remains UNKNOWN')
