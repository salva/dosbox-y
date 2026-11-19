"""Canonical review plan and authorized JVM handshake; sealing never starts effects."""
import array
import os
import socket
import struct
import time
from pathlib import Path
import sys

sys.path.append(str(Path(__file__).parent))
import effect_contract as c


def plan(ident):
    c.require(c.HEX.fullmatch(ident), 'wrong allocation identifier')
    paths = dict(supervisor_python=str(c.PY), python=str(c.PY),
                 gates=str(c.GATES), java=str(c.JDK/'bin/java'), java_home=str(c.R/'java-home'),
                 project=str(c.R/'project'), fixture=str(c.INPUT/'routing.com'), consumer=str(c.R/'consumer'),
                 launcher=str(c.R/'consumer/Ghidra/Extensions/DOSBoxManagedLua/lib/DOSBoxManagedLua.jar'),
                 extension=str(c.R/'consumer/Ghidra/Extensions/GhidraMCP/lib/GhidraMCP-7.0.0.jar'))
    classes = str(c.INPUT/'classes')
    cp = [classes, *sorted(map(str, (c.R/'consumer/Ghidra').rglob('*.jar')))]
    c.require(len(cp) == 204, 'unexpected classpath length')
    inv = c.inputs()
    # Include exact paths for the JVM code-source checks, not a classpath assertion alone.
    runtime = {paths[k]: {'sha256': inv[paths[k]][3]} for k in ('launcher', 'extension')}
    catalog = str(c.INPUT/'offline-catalog.json')
    return dict(format='combined-effect-plan-v1', guest=ident, image=c.IMAGE,
                manifest=runtime, inventory=inv, classpath=cp, paths=paths,
                catalog={'path':catalog, 'sha256':inv[catalog][3]}, environment=c.BRIDGE,
                commands=c.commands(cp), absent=list(map(str,c.ABSENT)))


def admission():
    c.guest()
    c.protected(c.CONTROL/'allocation', leaf=True)
    c.protected(c.CONTROL/'authorize.json', leaf=True)
    c.protected(c.PLAN, leaf=True)
    ident = c.read(c.CONTROL/'allocation', 65).decode().removesuffix('\n')
    d, digest = c.load(c.PLAN)
    permit, _ = c.load(c.CONTROL/'authorize.json', 4096)
    c.require(permit == dict(format='combined-effect-permit-v1', guest=ident, image=c.IMAGE,
                             phase='FIRST_AND_ONLY', plan_sha256=digest), 'wrong admission binding')
    c.require(d == plan(ident), 'at-use plan mismatch')
    c.require(not os.path.lexists(c.GATES/'scenario.abort'), 'scenario aborted')
    return d, digest


def lineage(pid):
    fields = (Path('/proc') / str(pid) / 'stat').read_text().rsplit(') ', 1)[1].split()
    c.require(fields[0] not in ('Z', 'X', 'x'), 'handoff process not live')
    return dict(pid=pid, parent=int(fields[1]), start_ticks=fields[19])


def require_supervisor_peer(channel, supervisor):
    # For an anonymous Linux socketpair SO_PEERCRED reports its creator.
    pid, uid, gid = struct.unpack('3i', channel.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
    c.require((pid, uid, gid) == (supervisor['pid'], c.UID, c.UID), 'wrong private gate peer')


def consume_handoff(channel, owner, supervisor, digest, allocation):
    require_supervisor_peer(channel, supervisor)
    expected = f"{allocation} {digest} {supervisor['pid']} {supervisor['start_ticks']} {owner['pid']} {owner['start_ticks']}\n".encode('ascii')
    consume_packet(channel, expected, time.monotonic() + 2, sender=supervisor['pid'])


def recv_packet(channel, cap):
    data, ancillary, flags, _ = channel.recvmsg(cap, socket.CMSG_SPACE(12), socket.MSG_CMSG_CLOEXEC)
    for level, kind, payload in ancillary:
        if (level, kind) == (socket.SOL_SOCKET, socket.SCM_RIGHTS):
            fds = array.array('i')
            fds.frombytes(payload[:len(payload) - len(payload) % fds.itemsize])
            for fd in fds:
                os.close(fd)
    # MSG_CMSG_CLOEXEC is echoed by Linux, not a message property.
    return data, ancillary, flags & ~socket.MSG_CMSG_CLOEXEC


def consume_packet(channel, expected, deadline, sender=None):
    c.require(channel.getsockopt(socket.SOL_SOCKET, socket.SO_TYPE) == socket.SOCK_SEQPACKET,
              'wrong private release socket type')
    left = deadline - time.monotonic()
    c.require(left > 0, 'private frame deadline expired; no replay')
    channel.settimeout(left)
    channel.setsockopt(socket.SOL_SOCKET, socket.SO_PASSCRED, 1)
    frame, ancillary, flags = recv_packet(channel, len(expected) + 1)
    c.require(not flags and frame == expected and len(ancillary) == 1 and
              ancillary[0][:2] == (socket.SOL_SOCKET, socket.SCM_CREDENTIALS) and len(ancillary[0][2]) == 12,
              'missing or mismatched private frame; no replay')
    pid, uid, gid = struct.unpack('3i', ancillary[0][2])
    c.require((uid, gid) == (c.UID, c.UID) and (sender is None or pid == sender), 'wrong packet writer')
    return pid


def send_packet(channel, frame):
    c.require(channel.send(frame) == len(frame), 'uncertain private send; no replay')


def release_frame(phase, nonce, binding=''):
    c.require(c.re.fullmatch('[0-9a-f]{32}', nonce), 'wrong release nonce')
    if phase == 'BEFORE':
        c.require(not binding, 'unexpected BEFORE binding')
        return f'release BEFORE {nonce}\n'.encode('ascii')
    c.require(phase == 'DURING' and c.re.fullmatch(r'[1-9][0-9]{0,15}( [1-9][0-9]{0,15}){10}', binding),
              'wrong DURING owner/load binding')
    return f'release DURING {nonce} {binding}\n'.encode('ascii')


def consume_release(phase, nonce, millis, binding=''):
    c.require(0 < millis <= 150_000, 'wrong release deadline')
    owner = lineage(os.getppid())
    supervisor = lineage(owner['parent'])
    c.require(supervisor['parent'] == 0, 'release supervisor is not guest init')
    deadline = time.monotonic() + millis / 1000
    frame = release_frame(phase, nonce, binding)
    with socket.socket(fileno=0) as channel:
        require_supervisor_peer(channel, supervisor)
        if phase == 'DURING':
            channel.settimeout(millis / 1000)
            send_packet(channel, b'checked ' + frame)
        consume_packet(channel, frame, deadline, sender=supervisor['pid'])
        if phase == 'DURING':
            consume_packet(channel, b'commit ' + frame, deadline, sender=supervisor['pid'])
            left = deadline - time.monotonic()
            c.require(left > 0, 'private release completion expired')
            channel.settimeout(left)
            data, ancillary, flags = recv_packet(channel, 1)
            c.require(not (data or ancillary or flags), 'unexpected packet after DURING commit')
    c.require(owner == lineage(owner['pid']) and supervisor == lineage(owner['parent']),
              'release lineage shifted')


def main(args):
    if len(args) == 3 and args[0] == '--jvm-before':
        consume_release('BEFORE', args[1], int(args[2]))
        return
    if len(args) == 4 and args[0] == '--jvm-during':
        consume_release('DURING', args[1], int(args[3]), args[2])
        return
    if args == ['--seal']:
        # An inert sealing guest receives no authorize.json; stdout is a bounded
        # export. An allocator must independently bind the supplied allocation ID.
        c.guest()
        c.require(not os.path.lexists(c.CONTROL/'authorize.json'), 'seal cannot carry effect authority')
        c.roots(fresh=True)
        c.protected(c.CONTROL/'allocation', leaf=True)
        data = c.encode(plan(c.read(c.CONTROL/'allocation', 65).decode().removesuffix('\n')))
        c.require(len(data) <= c.CAP, 'descriptor exceeds export cap')
        sys.stdout.buffer.write(data)
        return
    modes = {'--jvm-consume', '--jvm-recheck'}
    c.require(len(args) == 2 and args[0] in modes and args[1] == str(c.PLAN), 'wrong verifier entry')
    d, digest = admission()
    parent = os.getppid()
    owner = lineage(parent)
    supervisor = lineage(owner['parent'])
    c.require(supervisor['parent'] == 0, 'handoff supervisor is not guest init')
    spec = d['commands']['verifier' if args[0] == '--jvm-consume' else 'verifier_recheck']
    c.process(os.getpid(), spec, parent=parent)
    if args[0] == '--jvm-consume':
        with socket.socket(fileno=0) as channel:
            consume_handoff(channel, owner, supervisor, digest, d['guest'])
        c.require(owner == lineage(parent) and supervisor == lineage(owner['parent']),
                  'JVM handoff identity shifted at consumption')
    print(c.encode({'paths': d['paths'], 'manifest': d['manifest']}).decode(), end='')


if __name__ == '__main__':
    c.python_search()
    main(sys.argv[1:])
