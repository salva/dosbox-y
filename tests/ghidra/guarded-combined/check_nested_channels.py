"""Private inert nested-socket fixture; control is via pipes, not the sockets."""
import json
import os
from pathlib import Path
import socket
import subprocess
import sys

from effect_channels import exact_fd_owners, rmi_pair, unix_pair
from effect_supervisor import channel_owners, sockets


def start(role, *args, fds=()):
    return subprocess.Popen([sys.executable, '-SB', __file__, role, *map(str, args)],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, pass_fds=fds, text=True)


def say(text):
    print(text, flush=True)


def receive(stream):
    line = stream.readline(256)
    if not line.endswith('\n'):
        raise ValueError('missing or oversized fixture frame')
    return line[:-1]


def command(child, verb):
    print(verb, file=child.stdin, flush=True)
    if receive(child.stdout) != verb:
        raise ValueError('wrong fixture response')


def relay(child, on_replace=lambda: None):
    while True:
        verb = receive(sys.stdin)
        command(child, verb)
        if verb == 'replace':
            on_replace()
        if verb == 'close' and child.wait(timeout=3) != 0:
            raise ValueError('fixture child nonzero wait')
        say(verb)
        if verb == 'close':
            return


def inner(first, replacement):
    if first != 3:
        os.dup2(first, 3)
        os.close(first)
    say(os.getpid())
    duplicate = None
    while True:
        verb = receive(sys.stdin)
        if verb == 'duplicate':
            duplicate = os.dup(3)
        elif verb == 'drop':
            os.close(duplicate)
        elif verb == 'replace':
            os.dup2(replacement, 3)
            os.close(replacement)
        elif verb == 'close':
            os.close(3)
            say(verb)
            return
        else:
            raise ValueError('unknown fixture command')
        say(verb)


def middle(port):
    with socket.create_connection(('127.0.0.1', port)):
        old, remote_old = socket.socketpair()
        new, remote_new = socket.socketpair()
        fds = remote_old.fileno(), remote_new.fileno()
        child = start('inner', *fds, fds=fds)
        remote_old.close()
        remote_new.close()
        say(f'{os.getpid()} {receive(child.stdout)}')
        with old, new:
            relay(child, old.close)


def outer():
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(4)
        port = listener.getsockname()[1]
        child = start('middle', port)
        accepted, _ = listener.accept()
        with accepted:
            say(f'{receive(child.stdout)} {port}')
            relay(child)


def identity(pid, parent):
    proc = Path('/proc') / str(pid)
    tail = (proc/'stat').read_text().rsplit(')', 1)[1].split()
    if int(tail[1]) != parent or os.readlink(proc/'exe') != sys.executable:
        raise ValueError('wrong nested identity')
    return pid, int(tail[19])


def probe(allocation, mode):
    status = dict(line.split(':', 1) for line in Path('/proc/self/status').read_text().splitlines())
    if (os.getpid(), os.getuid(), int(status['CapEff'], 16), int(status['NoNewPrivs'])) != (1, 65534, 0, 1):
        raise ValueError('not the restricted fixture guest')
    j = start('outer')
    lp, dp, port = map(int, receive(j.stdout).split())

    def chain():
        return [identity(j.pid, os.getpid()), identity(lp, j.pid), identity(dp, lp)]

    def sample():
        before = chain()
        snapshot = channel_owners()
        link = snapshot[dp]['3']
        pair = unix_pair(int(link.removeprefix('socket:[').removesuffix(']')))
        exact_fd_owners(pair['inodes'][0], snapshot, dp, '3')
        pair['lua_fd'] = exact_fd_owners(pair['inodes'][1], snapshot, lp)
        tcp = rmi_pair(sockets(), snapshot, j.pid, lp, port)
        if before != chain():
            raise ValueError('fixture process identities changed')
        return before, pair, tcp

    held = sample()

    def same():
        if sample() != held:
            raise ValueError('fixture ownership replaced')

    def refused(diagnostic):
        try:
            same()
        except ValueError as exc:
            if not str(exc).startswith(diagnostic):
                raise
        else:
            raise ValueError('unexpected acceptance: ' + diagnostic)
        say('refused: ' + diagnostic)

    same()
    say(f'nested reciprocal UNIX and TCP metadata: {held}')
    command(j, 'duplicate')
    refused('wrong or shared socket FD owner')
    command(j, 'drop')
    same()
    # Do not take a sample while this second duplicate exists.
    command(j, 'duplicate')
    command(j, 'drop')
    same()
    say('equal samples across a known transient duplicate; not durable exclusion')
    command(j, 'replace')
    refused('fixture ownership replaced')
    command(j, 'close')
    if j.wait(timeout=3) != 0 or {j.pid, lp, dp} & channel_owners().keys():
        raise ValueError('fixture closure not settled')
    evidence = dict(allocation=allocation, child_wait=0, kind='INERT_NESTED_CHANNELS',
                    checks=['stable', 'duplicate_refused', 'transient_not_excluded', 'replacement_refused'],
                    waits=['inner', 'middle', 'outer'])
    with open('/tmp/receipt.json', 'x', encoding='ascii') as out:
        out.write(json.dumps(evidence, sort_keys=True, separators=(',', ':')) + '\n')
    say('nested-receipt-written')
    if mode == 'forced':
        os.execv('/bin/sleep', ['sleep', '60'])


if __name__ == '__main__':
    role, *args = sys.argv[1:]
    if role == 'inner':
        inner(*map(int, args))
    elif role == 'middle':
        middle(*map(int, args))
    elif role == 'outer':
        outer()
    elif role == 'probe' and len(args) == 2 and args[1] in ('nested', 'forced'):
        probe(*args)
    else:
        raise ValueError('unknown fixture role')
