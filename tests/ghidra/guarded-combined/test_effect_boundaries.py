"""Inert controls only: no installed or native invocation."""
import os
from pathlib import Path
import socket
import sys
import tempfile
import unittest
from unittest.mock import patch

import effect_admission as a
import effect_channels as ch
import effect_contract as c
import effect_supervisor as s
from effect_terminal import CLOSURE, terminal


class Handoff(unittest.TestCase):
    def test_exact_and_refusals(self):
        supervisor = a.lineage(os.getpid())
        owner = dict(pid=912, start_ticks='98')
        allocation, digest = 'b'*64, 'c'*64
        frame = f"{allocation} {digest} {os.getpid()} {supervisor['start_ticks']} 912 98\n".encode()
        with patch.object(c, 'UID', os.getuid()):
            for wire, peer, accepted in (
                (frame, supervisor, True), (b'', supervisor, False),
                (frame+frame, supervisor, False), (frame[:-3]+b'97\n', supervisor, False),
                (frame, dict(supervisor, pid=os.getpid()+1), False),
            ):
                writer, reader = socket.socketpair()
                with writer, reader:
                    writer.sendall(wire)
                    writer.shutdown(socket.SHUT_WR)
                    if accepted or wire == frame+frame:
                        a.consume_handoff(reader, owner, peer, digest, allocation)
                        if wire == frame+frame:
                            with self.assertRaises(ValueError):
                                a.consume_exact(reader, a.before_frame('a'*32), 1, final=True)
                            continue
                    with self.assertRaises(ValueError):
                        a.consume_handoff(reader, owner, peer, digest, allocation)


class Channels(unittest.TestCase):
    def test_reciprocal_pair_and_duplicate_refusal(self):
        x, y = socket.socketpair()
        with x, y:
            self.assertEqual(ch.unix_pair(os.fstat(x.fileno()).st_ino)['inodes'],
                             [os.fstat(p.fileno()).st_ino for p in (x,y)])
            pid = os.getpid()
            inode = os.fstat(y.fileno()).st_ino
            self.assertEqual(ch.exact_fd_owners(inode, {pid:s.fds(pid)}, pid), str(y.fileno()))
            dup = os.dup(y.fileno())
            try:
                with self.assertRaisesRegex(ValueError, 'wrong or shared'):
                    ch.exact_fd_owners(inode, {pid:s.fds(pid)}, pid)
            finally:
                os.close(dup)

    def test_rmi_normalization_and_refusals(self):
        tables = {'tcp':[['0:', '0100007F:B000', '0100007F:9876', '01', '', '', '', '', '', '101']],
                  'tcp6':[['0:', '0000000000000000FFFF00000100007F:9876',
                            '0000000000000000FFFF00000100007F:B000', '01', '', '', '', '', '', '102']]}
        snapshot = {123:{'8':'socket:[102]'}, 124:{'9':'socket:[101]'}}
        self.assertEqual(ch.rmi_pair(tables, snapshot, 123, 124, 0x9876),
                         {'inodes':[102,101], 'fds':['8','9']})
        with self.assertRaises(ValueError):
            ch.rmi_pair(tables, snapshot, 124, 123, 0x9876)
        tables['tcp'][0][1] = '00000000:B000'
        with self.assertRaises(ValueError):
            ch.rmi_pair(tables, snapshot, 123, 124, 0x9876)

    def test_teardown_refuses_live_inode_and_reused_pid(self):
        evidence = dict(lua={'pid':11}, dosbox={'pid':12}, fd3_pair={'inodes':[31,32]}, rmi_pair={'inodes':[33,34]})
        tables = {k:[] for k in ('unix','tcp','tcp6')}
        s.native_channels_absent(evidence, {}, tables)
        with self.assertRaises(ValueError):
            s.native_channels_absent(evidence, {11:{}}, tables)
        with self.assertRaises(ValueError):
            s.native_channels_absent(evidence, {13:{'8':'socket:[33]'}}, tables)


class Helper(unittest.TestCase):
    def test_waiting_harmless_helper(self):
        with tempfile.TemporaryDirectory() as root:
            spec = c.command([Path(sys.executable).resolve(), '-ISB', '-c',
                              'import sys; sys.exit(sys.stdin.buffer.read()!=b"inert")'],
                             {'LANG':'C.UTF-8'}, root)
            self.assertEqual(s.helper(spec,b'inert')['wait'], 0)
            with self.assertRaisesRegex(ValueError, 'helper refused'):
                s.helper(spec,b'wrong')


class Terminal(unittest.TestCase):
    def test_exact_projection_and_refusals(self):
        with tempfile.TemporaryDirectory() as root:
            p = Path(root)
            def put(name, value):
                (p/(name+'.json')).write_bytes(c.encode(value))
            for tag, data in CLOSURE.items():
                (p/(tag+'_CLOSED_NORMAL.receipt')).write_text(data)
            owner = lambda pid: dict(pid=pid, start_ticks=str(pid*100))
            jvm, x, console, lua, dos = map(owner, range(5,10))
            put('JVM_WAIT', dict(pid=jvm['pid'],wait=0))
            put('X_WAIT', dict(pid=x['pid'],wait=0))
            nonce = 'a'*32
            put('ACTIVE_CLIENT', {'value':dict(console,nonce=nonce)})
            reap = dict(console, nonce=nonce, wait=0, stdin_eof=True, stdout_eof=True)
            put('ACTIVE_CLIENT_REAP_CONSUMED', {'value':reap})
            native = dict(lua=lua,dosbox=dos,fd3_pair={'inodes':[21,22]},rmi_pair={'inodes':[23,24]})
            put('NATIVE_CHANNELS_ABSENT', dict(lua_pid=8,lua_start='800',dosbox_pid=9,dosbox_start='900',
                                            fd3_inodes=[21,22],rmi_inodes=[23,24]))
            self.assertEqual(terminal(p,jvm,x,native,console)['wait_boundary'],'NOT_INDEPENDENTLY_OBSERVED')
            put('ACTIVE_CLIENT_REAP_CONSUMED', {'value':dict(reap,wait=-9)})
            with self.assertRaises(ValueError):
                terminal(p,jvm,x,native,console)
            put('ACTIVE_CLIENT_REAP_CONSUMED', {'value':reap})
            with self.assertRaises(ValueError):
                terminal(p,jvm,x,dict(native,lua=owner(11)),console)


if __name__ == '__main__':
    unittest.main()
