# SPDX-License-Identifier: GPL-2.0-or-later
"""One-shot off-path disposal evidence intake. No native/control stream access."""
from dataclasses import dataclass
import os
from pathlib import Path
import re
import socket
import stat
import struct


@dataclass(frozen=True)
class Owner:
    namespace: str
    pid: int
    start: int
    uid: int
    gid: int
    parent: int


def owner(pid):
    """Sample in the receiver's PID namespace, before Dispose, never after reap."""
    p = Path('/proc') / str(pid)
    namespace = os.readlink(p / 'ns/pid')
    fields = (p / 'stat').read_text().rsplit(')', 1)[1].split()
    if fields[0] in ('Z', 'X', 'x'):
        raise ValueError('owner not live')
    attrs = (p / 'status').read_text().splitlines()
    # Linux SCM_CREDENTIALS default credentials use real UID/GID.
    ids = {k: int(v.split()[0]) for k, v in (s.split(':', 1) for s in attrs) if k in ('Uid', 'Gid')}
    return Owner(namespace, pid, int(fields[19]), ids['Uid'], ids['Gid'], int(fields[1]))


from effect_channels import exact_fd_owners, rmi_pair, unix_pair


@dataclass(frozen=True)
class Held:
    jvm: Owner
    host: Owner
    child: Owner
    pipes: tuple
    managed: tuple
    rmi: tuple


def held(jvm, host, child, port, fd_snapshot, socket_tables):
    """Off-path DURING sample; recheck immediately before Dispose.

    Snapshot is from the existing private allocation metadata census. An
    independent live Java handle/start sample must bracket this capture. The
    allocation must prevent transient extra holders through use; these samples
    do not establish exclusion or post-disposal closure by themselves.
    """
    ids = tuple(map(owner, (jvm, host, child)))
    j, h, c = ids
    if (len({jvm, host, child}) != 3 or j.namespace != os.readlink('/proc/self/ns/pid')
            or h.namespace != j.namespace or c.namespace != j.namespace
            or (h.parent, c.parent) != (jvm, host) or not j.start <= h.start <= c.start):
        raise ValueError('wrong live owner lineage')
    snapshot = fd_snapshot()
    tables = socket_tables()
    pipes = []
    for fd in ('0', '1', '2'):
        target = snapshot[host][fd]
        owners = {(pid, n) for pid, fds in snapshot.items() for n, link in fds.items() if link == target}
        other = owners - {(host, fd)}
        if not re.fullmatch(r'pipe:\[[1-9][0-9]*\]', target) or len(other) != 1:
            raise ValueError('missing exclusive Java/host pipe')
        peer, peerfd = next(iter(other))
        if peer != jvm or (host, fd) not in owners or any(target == p[0] for p in pipes):
            raise ValueError('wrong Java/host pipe peer')
        pipes.append((target, fd, peerfd))
    m = re.fullmatch(r'socket:\[([1-9][0-9]*)\]', snapshot[child]['3'])
    if m is None:
        raise ValueError('missing managed FD3')
    inode = int(m[1])
    pair = unix_pair(inode)
    exact_fd_owners(inode, snapshot, child, '3')
    lua_fd = exact_fd_owners(pair['inodes'][1], snapshot, host)
    rmi = rmi_pair(tables, snapshot, jvm, host, port)
    if lua_fd == rmi['fds'][1] or tuple(map(owner, (jvm, host, child))) != ids:
        raise ValueError('changed DURING owner or overlapping channels')
    return Held(*ids, tuple(pipes), (tuple(pair['inodes']), tuple(map(tuple, pair['cookies'])), lua_fd),
                (tuple(rmi['inodes']), tuple(rmi['fds'])))


class ReceiptSocket:
    """Fresh socket in pre-authorized private directory; caller owns its lifetime.

    The directory must not be replaceable through an ancestor or writable by
    untrusted peers with the owner UID. Mode checks alone cannot establish that.
    Collector runs in the same PID namespace. Take only after the retained host
    exit and with no remaining eligible sender. Never wait on this socket.
    """
    def __init__(self, path):
        directory = Path(path).parent.lstat()
        if (not stat.S_ISDIR(directory.st_mode) or directory.st_uid != os.getuid()
                or directory.st_mode & 0o077):
            raise ValueError('receipt directory is not private')
        self.socket = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM | socket.SOCK_NONBLOCK)
        try:
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_PASSCRED, 1)
            self.socket.bind(str(path))  # no replacement or unlink on conflict
        except BaseException:
            self.socket.close()
            raise
        self.used = False

    def take(self, expected):
        if self.used:
            return None
        self.used = True
        try:
            data, ancillary, flags, _ = self.socket.recvmsg(512, socket.CMSG_SPACE(12), socket.MSG_CMSG_CLOEXEC)
            # Never retain a descriptor attached to a rejected packet.
            for level, kind, payload in ancillary:
                if level == socket.SOL_SOCKET and kind == socket.SCM_RIGHTS:
                    for (fd,) in struct.iter_unpack('i', payload):
                        os.close(fd)
            if flags & (socket.MSG_TRUNC | socket.MSG_CTRUNC) or ancillary != [(socket.SOL_SOCKET, socket.SCM_CREDENTIALS,
                                      struct.pack('iii', expected.pid, expected.uid, expected.gid))]:
                return None
            try:
                self.socket.recv(1)
            except BlockingIOError:
                return data
            return None  # any second queued packet invalidates this fresh slot
        except OSError:
            return None
        finally:
            self.socket.close()


# This only matches the positive owner-local branch. Other diagnostics remain
# useful as raw evidence but cannot be interpreted as non-delivery or normal.
CLOSE = re.compile(rb'teardown-v1 ([1-9][0-9]*) ([1-9][0-9]*) stdin-eof matched-success '
                   rb'([1-9][0-9]*) not-attempted not-attempted false - (-|true) true '
                   rb'returned-success owner-pid-match reaped ([1-9][0-9]*) exit 0'
                   rb'(?: step-v1(?: [0-9]+){6})?')


def joined_close(packet, host, child, java_owner, java_report):
    """Correlate named owner-local facts; does not certify exclusive channel closure.

    `java_owner` must come from matching the *actual* callback Process and its
    handle to the held JVM/host, not a PID lookup following the callback. The
    caller must separately hold continuous exclusion through collection.
    """
    match = CLOSE.fullmatch(packet or b'')
    if match is None or java_owner != host or os.readlink('/proc/self/ns/pid') != host.namespace:
        return None
    lua, guest, generation, eof, reaped = match.groups()
    if (child.namespace != host.namespace or child.parent != host.pid or host.pid == child.pid
            or host.start <= 0 or child.start < host.start
            or int(lua) != host.pid or int(guest) != child.pid or guest != reaped
            or java_report != f'child_report {child.pid} reaped exit 0'):
        return None
    return int(generation), eof == b'true'


def terminal_status(packet, during, before_dispose, java_owner, java_report):
    """Join only unchanged DURING and at-use bindings; never infer full closure.

    FD3 peer EOF (if present) isn't local descriptor closure. Lua close_io
    doesn't return raw closes, and the current Trace RMI lifecycle evidence
    doesn't identify a peer EOF of the retained exclusive socket. There is no
    NORMAL constructor on this offline path.
    """
    if during is None or during != before_dispose:
        return 'UNKNOWN', None
    return 'UNKNOWN', joined_close(packet, during.host, during.child, java_owner, java_report)
