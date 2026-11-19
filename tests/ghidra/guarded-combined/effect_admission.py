"""Canonical review plan and authorized JVM handshake; sealing never starts effects."""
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


def consume_handoff(channel, owner, supervisor, digest, allocation):
    # Linux SO_PEERCRED on an anonymous socketpair reports its creator. Unlike
    # a pipe or regular file, a socket cannot be reopened through /proc/pid/fd.
    pid, uid, gid = struct.unpack('3i', channel.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
    c.require((pid, uid, gid) == (supervisor['pid'], c.UID, c.UID), 'wrong JVM handoff peer')
    expected = f"{allocation} {digest} {pid} {supervisor['start_ticks']} {owner['pid']} {owner['start_ticks']}\n".encode('ascii')
    data = bytearray()
    deadline = time.monotonic() + 2
    while len(data) <= len(expected):
        left = deadline - time.monotonic()
        c.require(left > 0, 'JVM handoff deadline expired')
        channel.settimeout(left)
        part = channel.recv(len(expected) + 1 - len(data))
        if not part:
            break
        data.extend(part)
    c.require(data == expected, 'missing, stale or repeated JVM handoff')


def main(args):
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
