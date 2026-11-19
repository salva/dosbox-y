#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Inert test of the generated Lua datagram sender with the pinned luaposix."""
from contextlib import ExitStack
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile

sender, runtime, scratch = (Path(p).resolve() for p in sys.argv[1:])
script = """
local sink=assert(loadfile(os.getenv('TEST_SENDER')))()
sink(os.getenv('TEST_SOCKET'),{child_pid=23,stop='stdin-eof',close='matched-success',
 generation=7,term='not-attempted',kill='not-attempted',pending_at_stop=false,
 child_close_io_returned=true,trace_close='returned-success',reap_pid_join='owner-pid-match',
 step={admission=3,consumed=4,load=7,before=0,snap=2,tx=3}},
 {state='reaped',pid=23,kind='exit',value=0})
"""
with tempfile.TemporaryDirectory(prefix='dg.', dir=scratch) as root:
    # Use a short relative address in this inert test (pathname transport is the same).
    env = {'LUA_CPATH': str(runtime / 'lib/dosbox-ghidra/lua/5.4/?.so'),
           'TEST_SENDER': str(sender), 'TEST_SOCKET': 'sink'}
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as receiver:
        receiver.setsockopt(socket.SOL_SOCKET, socket.SO_PASSCRED, 1)
        # Linux resolves this short bind address inside our private temp directory.
        old = os.getcwd()
        try:
            os.chdir(root)
            receiver.bind('sink')
        finally:
            os.chdir(old)
        receiver.settimeout(2)

        def send():
            child = subprocess.Popen(['/usr/bin/lua5.4', '-e', script], cwd=root, env=env)
            try:
                assert child.wait(timeout=2) == 0
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait()
                raise
            return child.pid

        pid = send()
        data, anc, flags, _ = receiver.recvmsg(512, socket.CMSG_SPACE(struct.calcsize('iii')))
        assert not flags and len(anc) == 1 and anc[0][:2] == (socket.SOL_SOCKET, socket.SCM_CREDENTIALS)
        assert struct.unpack('iii', anc[0][2]) == (pid, os.getuid(), os.getgid())
        assert data == (f'teardown-v1 {pid} 23 stdin-eof matched-success 7 not-attempted not-attempted '
                        'false - - true returned-success owner-pid-match reaped 23 exit 0 step-v1 3 4 7 0 2 3').encode()
        receiver.setblocking(False)
        try:
            receiver.recv(512)
        except BlockingIOError:
            pass
        else:
            raise AssertionError('unexpected additional datagram')
        # Saturate the queue without consuming. An absent consumer must not stall the helper.
        with ExitStack() as stack:
            # Distinct senders rule out filling only one sender's send buffer.
            queued = 0
            address = str(Path(root) / 'sink')
            for _ in range(4096):
                filler = stack.enter_context(socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM | socket.SOCK_NONBLOCK))
                try:
                    filler.sendto(b'full', address)
                    queued += 1
                except BlockingIOError:
                    break
            else:
                raise AssertionError('could not establish a full queue')
            send()
            for _ in range(queued):
                assert receiver.recv(512) == b'full'
            try:
                receiver.recv(512)
            except BlockingIOError:
                pass
            else:
                raise AssertionError('unexpected datagram after saturation')
        Path(root, 'sink').unlink()
        send()
print('PASS one fixed datagram with kernel credentials; no blocking on full queue or missing sink')
