"""Bounded Linux socket metadata joins; never open a target FD.

These are snapshots, not evidence that the sampled owner consumed a Wait.
The caller must run them at the operation boundary and bracket process identity.
"""
import socket
import struct
import time

from effect_contract import require

_HEADER = struct.Struct('=IHHII')
_REQUEST = struct.Struct('=BBHIIIII')
_REPLY = struct.Struct('=BBBBIII')
_ATTR = struct.Struct('=HH')
_U32 = struct.Struct('=I')


def unix_peer(inode):
    """Query exactly one inode via SOCK_DIAG (no dump, path or peer FD)."""
    require(0 < inode < 2**32, 'invalid UNIX inode')
    request = _REQUEST.pack(socket.AF_UNIX, 0, 0, 0xffffffff, inode, 4, 0xffffffff, 0xffffffff)
    budget = time.monotonic() + 1
    with socket.socket(socket.AF_NETLINK, socket.SOCK_RAW, 4) as diag:
        diag.settimeout(max(0, budget - time.monotonic()))
        diag.sendto(_HEADER.pack(_HEADER.size + len(request), 20, 1, 1, 0) + request, (0, 0))
        left = budget - time.monotonic()
        require(left > 0, 'UNIX diagnostic budget expired')
        diag.settimeout(left)
        data, _, flags, sender = diag.recvmsg(4096)
    require(sender == (0, 0) and not flags and len(data) >= _HEADER.size + _REPLY.size,
            'truncated or unavailable UNIX diagnostic')
    size, kind, nflags, seq, port = _HEADER.unpack_from(data)
    require(size == len(data) and kind == 20 and nflags == 0 and seq == 1,
            'unexpected UNIX diagnostic response')
    family, socktype, state, pad, ino, lo, hi = _REPLY.unpack_from(data, _HEADER.size)
    require((family, socktype, state, pad, ino) == (socket.AF_UNIX, socket.SOCK_STREAM, 1, 0, inode),
            'not the requested established UNIX stream')
    offset = _HEADER.size + _REPLY.size
    peer = None
    while offset < size:
        require(size - offset >= _ATTR.size, 'short UNIX diagnostic attribute')
        length, tag = _ATTR.unpack_from(data, offset)
        require(_ATTR.size <= length <= size - offset, 'bad UNIX diagnostic attribute length')
        if tag == 2:  # UNIX_DIAG_PEER
            require(peer is None and length == 8, 'bad UNIX peer attribute')
            peer, = _U32.unpack_from(data, offset + _ATTR.size)
        offset += (length + 3) & ~3
    require(offset == size and peer and peer != inode, 'absent UNIX peer')
    return peer, (lo, hi)


def unix_pair(inode, query=unix_peer):
    peer, cookie = query(inode)
    reverse, peer_cookie = query(peer)
    require(reverse == inode and query(inode) == (peer, cookie), 'UNIX peer changed during observation')
    return dict(inodes=[inode, peer], cookies=[list(cookie), list(peer_cookie)])


def exact_fd_owners(inode, snapshot, expected_pid, expected_fd=None):
    link = f'socket:[{inode}]'
    owners = [(pid, fd) for pid, fds in snapshot.items() for fd, target in fds.items() if target == link]
    require(len(owners) == 1 and owners[0][0] == expected_pid and
            (expected_fd is None or owners[0][1] == expected_fd), 'wrong or shared socket FD owner')
    return owners[0][1]


def rmi_pair(tables, snapshot, jvm, lua, port):
    """Require exact reverse established loopback tuple, both owned ends."""
    def endpoint(value):
        address, hex_port = value.split(':')
        require(address in ('0100007F', '0000000000000000FFFF00000100007F'), 'RMI not IPv4 loopback')
        return int(hex_port, 16)

    rows = [r for family in ('tcp', 'tcp6') for r in tables[family] if r[3] == '01']
    # Normalize IPv4-mapped IPv6 (the Java side may use a dual-stack socket).
    def port_of(value):
        return int(value.rsplit(':', 1)[1], 16)
    server = [r for r in rows if port_of(r[1]) == port]
    client = [r for r in rows if port_of(r[2]) == port]
    require(len(server) == len(client) == 1, 'RMI endpoint multiplicity')
    s, = server
    l, = client
    require((endpoint(s[1]), endpoint(s[2])) == (endpoint(l[2]), endpoint(l[1])), 'RMI endpoints are not peers')
    ji, li = int(s[9]), int(l[9])
    require(ji > 0 and li > 0 and ji != li, 'RMI endpoints lack live distinct inodes')
    return dict(inodes=[ji, li], fds=[exact_fd_owners(ji, snapshot, jvm), exact_fd_owners(li, snapshot, lua)])
