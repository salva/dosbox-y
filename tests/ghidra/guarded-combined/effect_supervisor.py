"""One-shot combined controller. No shell, no relaunch, no cleanup by name."""
import asyncio
import os
from pathlib import Path
import secrets
import socket
import stat
import subprocess as sp
import sys
import time

sys.path.append(str(Path(__file__).parent))
import effect_contract as c
from effect_admission import admission, consume_packet, release_frame, send_packet
from effect_channels import exact_fd_owners, rmi_pair, unix_pair
from effect_terminal import terminal

SOCKET = Path('/tmp/.X11-unix/X292')
LOCK = Path('/tmp/.X292-lock')


def sockets():
    tables = {}
    for name in ('tcp','tcp6','udp','udp6','unix'):
        lines = (Path('/proc/net')/name).read_text().splitlines()[1:]
        c.require(len(lines) < 256, 'socket evidence exceeds bound')
        tables[name] = [line.split() for line in lines]
    return tables


def fds(pid):
    p = Path('/proc')/str(pid)/'fd'
    names = sorted(p.iterdir())
    c.require(len(names) < 512, 'FD evidence exceeds bound')
    result = {}
    for f in names:
        try:
            result[f.name] = os.readlink(f)
        except FileNotFoundError:
            if pid != os.getpid():
                continue  # an unrelated transient JVM file can close during the scan
    return result


def listener(t, jvm):
    rows = [(family,r) for family in ('tcp','tcp6') for r in t[family] if r[3] == '0A']
    c.require(len(rows) == 1 and rows[0][1][1] in ('0100007F:1F99','0000000000000000FFFF00000100007F:1F99') and
              'socket:['+rows[0][1][9]+']' in fds(jvm).values(), 'wrong sole application listener')
    c.require(not t['udp'] and not t['udp6'], 'unexpected UDP endpoint')


def child(spec, **kwargs):
    return sp.Popen(spec['argv'], cwd=spec['cwd'], env=spec['env'], close_fds=True, **kwargs)


def helper(spec, payload):
    p = child(spec, stdin=sp.PIPE, stdout=sp.DEVNULL, stderr=sp.DEVNULL)
    try:
        end = time.monotonic() + 3
        while True:
            try:
                facts = c.process(p.pid, spec, parent=os.getpid())
                break
            except (OSError, ValueError):
                if p.poll() is not None or time.monotonic() >= end:
                    raise
                time.sleep(.025)
        targets = fds(p.pid)
        c.require(set(targets) == {'0', '1', '2'} and targets['0'].startswith('pipe:[') and
                  targets['1'] == targets['2'] == '/dev/null', 'unexpected helper descriptors')
        p.communicate(payload, timeout=10)
        c.require(p.returncode == 0, 'X helper refused')
        # Do not export authority paths or contents of xauth's stdin.
        return dict(pid=p.pid, start_ticks=facts['start_ticks'], exe=facts['exe'], wait=0)
    finally:
        try:
            if p.poll() is None:
                force_reap(p, 'X_HELPER')
        finally:
            if p.stdin is not None:
                p.stdin.close()


def record(name, value):
    data = c.encode(value)
    c.require(len(data) <= 1024*1024, 'receipt exceeds cap')
    with (c.GATES/name).open('xb') as stream:
        stream.write(data)


def force_reap(p, name):
    code = None
    try:
        try:
            p.kill()
        finally:
            code = p.wait(timeout=10)
    finally:
        try:
            record(name+'_CONTAINMENT.json', {'pid':p.pid, 'wait':code,
                   'owned_child_reap': 'UNKNOWN' if code is None else 'CONFIRMED'})
        except OSError:
            pass  # do not mask the original failure with a diagnostic failure


def finish_jvm(j):
    try:
        if not (c.GATES/'client_closed.go').is_file():
            (c.GATES/'scenario.abort').touch(exist_ok=True)
    finally:
        wait_owned(j,45,'JVM')


def handoff(j, writer, spec, supervisor, digest, allocation):
    """One frame on the private inherited socket; no pathname or mutable claim."""
    end = time.monotonic() + 5
    while True:
        try:
            actual = c.process(j.pid, spec, parent=os.getpid())
            break
        except (OSError, ValueError):
            if j.poll() is not None or time.monotonic() >= end:
                raise
            time.sleep(.025)
    frame = f"{allocation} {digest} {supervisor['pid']} {supervisor['start_ticks']} {j.pid} {actual['start_ticks']}\n".encode('ascii')
    c.require(len(frame) <= 256, 'oversize JVM handoff')
    writer.settimeout(1)
    send_packet(writer, frame)
    return actual


def wait_owned(p, seconds, name):
    try:
        code = p.wait(timeout=seconds)
    except sp.TimeoutExpired:
        force_reap(p, name)
        raise
    record(name+'_WAIT.json', {'pid':p.pid, 'wait':code})
    c.require(code == 0, name+' nonnormal wait')


def finish_x(x, spec, expected):
    try:
        c.require(expected is not None and x.poll() is None, 'X absent before ordered termination')
        c.require(c.process(x.pid, spec, parent=os.getpid()) == expected, 'X identity changed')
        x.terminate()
    except BaseException:
        if x.poll() is None:
            force_reap(x, 'X')
        raise
    wait_owned(x,15,'X')


def channel_owners():
    snapshot = {}
    pids = [p for p in Path('/proc').iterdir() if p.name.isdecimal()]
    c.require(len(pids) < 128, 'too many processes for channel ownership evidence')
    for p in pids:
        try:
            snapshot[int(p.name)] = fds(int(p.name))
        except FileNotFoundError:
            continue
    return snapshot


def native_owner(specs, jvm):
    raw = c.read(c.GATES/'NATIVE_OWNER.receipt', 96).decode('ascii')
    c.require(c.re.fullmatch(r'[1-9][0-9]{0,9} [1-9][0-9]{0,9} [1-9][0-9]{0,4}\n', raw), 'wrong native owner receipt')
    lp, dp, port = map(int, raw.split())
    lua = c.process(lp, specs['lua'], parent=jvm, lua_port=port)
    dos = c.process(dp, specs['dos'], parent=lp)
    snapshot = channel_owners()
    t = sockets()
    listener(t, jvm)
    dd = snapshot[dp]
    # Metadata only: no target FD is opened or read.
    match = c.re.fullmatch(r'socket:\[([0-9]+)\]', dd.get('3',''))
    c.require(match, 'missing native FD3 socket')
    fd3 = int(match[1])
    unix = unix_pair(fd3)
    exact_fd_owners(fd3, snapshot, dp, '3')
    unix['lua_fd'] = exact_fd_owners(unix['inodes'][1], snapshot, lp)
    rmi = rmi_pair(t, snapshot, jvm, lp, port)
    c.require(unix['lua_fd'] != rmi['fds'][1] and
              c.process(lp, specs['lua'], parent=jvm, lua_port=port) == lua and
              c.process(dp, specs['dos'], parent=lp) == dos,
              'native channel identity changed during observation')
    load = c.read(c.R/'receipts/native-load', 128).decode('ascii')
    c.require(c.re.fullmatch(r'dosbox-com-load-v1( (0|[1-9][0-9]{0,15})){8}\n', load),
              'invalid native load receipt')
    load_pids = list(map(int, load.split()[1:]))
    c.require(load_pids[:2] == [lp, dp], 'native owner and load receipts disagree')
    binding = ' '.join(map(str, [lp, dp, port, lua['start_ticks'], dos['start_ticks'], *load_pids[2:]]))
    return dict(lua=lua, dosbox=dos, fd3_pair=unix, rmi_pair=rmi, binding=binding, load=load)


def native_channels_absent(evidence, snapshot, tables):
    # PID and inode reuse refuse rather than silently switching owners. This
    # supplements the Java reap receipt; absence is not a wait result.
    c.require(all(evidence[key]['pid'] not in snapshot for key in ('lua', 'dosbox')),
              'native owner still present at teardown')
    fd3 = set(evidence['fd3_pair']['inodes'])
    rmi = set(evidence['rmi_pair']['inodes'])
    links = {f'socket:[{i}]' for i in fd3 | rmi}
    c.require(all(links.isdisjoint(targets.values()) for targets in snapshot.values()) and
              all(int(row[6]) not in fd3 for row in tables['unix']) and
              all(int(row[9]) not in rmi for family in ('tcp', 'tcp6') for row in tables[family]),
              'native channel still present at teardown')


def main():
    c.require(sys.argv[1:] == ['--descriptor',str(c.PLAN)], 'wrong supervisor entry')
    c.python_search()
    d, digest = admission()
    specs = d['commands']
    ourselves = c.process(os.getpid(), specs['supervisor'], parent=0)
    c.roots(fresh=True)
    before = sockets()
    c.require(not any(before.values()), 'preexisting guest channels')
    c.require(set(fds(os.getpid())) == {'0','1','2'}, 'inherited supervisor descriptors')
    c.require(not any(os.path.lexists(p) for p in (SOCKET, LOCK)), 'existing X endpoint')
    os.umask(0o077)
    record('SUPERVISOR.json', ourselves)
    from qualifier_checks import exact_live_catalog
    from effect_bridge import run_installed_bridge
    from combined_installed_sdk import qualify
    wrong = c.AUTH.with_name('.wrong-authority')
    auth_helpers = []
    for auth in (c.AUTH, wrong):
        with auth.open('xb'):
            pass
        spec = dict(specs['xauth'], argv=[*specs['xauth']['argv'][:-1],str(auth)])
        auth_helpers.append(helper(spec, ('add :292 MIT-MAGIC-COOKIE-1 '+secrets.token_hex(16)+'\n').encode()))
        info = auth.lstat()
        c.require(info.st_uid == c.UID and stat.S_IMODE(info.st_mode) == 0o600, 'nonprivate Xauthority')
    with (c.GATES/'x.out').open('xb') as out:
        x = child(specs['x'],stdin=sp.DEVNULL,stdout=out,stderr=sp.STDOUT)
        xfacts = None
        try:
            end = time.monotonic()+15
            while not SOCKET.is_socket() or not LOCK.is_file():
                c.require(time.monotonic() < end and x.poll() is None, 'owned X endpoint not ready')
                time.sleep(.05)
            c.require(int(LOCK.read_text()) == x.pid and SOCKET.lstat().st_uid == c.UID, 'wrong X endpoint owner')
            xfacts = c.process(x.pid, specs['x'], parent=os.getpid())
            probe_helpers = []
            for mode, auth in [('deny','/dev/null'),('deny',str(wrong)),('allow',str(c.AUTH))]:
                facts = helper(dict(specs['xprobe'],argv=specs['xprobe']['argv']+[mode],
                                    env=dict(specs['xprobe']['env'],XAUTHORITY=auth)), b'X')
                probe_helpers.append(dict(facts, expected=mode))
            xt = sockets()
            c.require(not any(xt[k] for k in xt if k != 'unix') and all(
                len(r) == 8 and r[7] in (str(SOCKET),'@'+str(SOCKET)) and
                'socket:['+r[6]+']' in fds(x.pid).values() for r in xt['unix']), 'unexpected X channels')
            record('X_AUTH.json', dict(process=xfacts, auth_helpers=auth_helpers, probe_helpers=probe_helpers,
                                       wrong_and_missing_denied=True, round_trip=True, channels=xt))
            writer, reader = socket.socketpair(type=socket.SOCK_SEQPACKET)
            for endpoint in (writer, reader):
                endpoint.setsockopt(socket.SOL_SOCKET, socket.SO_PASSCRED, 1)
            reader_link = f'socket:[{os.fstat(reader.fileno()).st_ino}]'
            with writer, reader, (c.GATES/'jvm.out').open('xb') as out:
                j = child(specs['jvm'],stdin=reader,stdout=out,stderr=sp.STDOUT)
                reader.close()
                try:
                    jfacts = handoff(j, writer, specs['jvm'], ourselves, digest, d['guest'])
                except BaseException:
                    writer.close()
                    finish_jvm(j)
                    raise
                try:
                    async def run_bridge(*args, **kwargs):
                        actual = c.process(j.pid,specs['jvm'],parent=os.getpid())
                        tables = sockets()
                        listener(tables,j.pid)
                        record('JVM_AND_LISTENER.json',dict(process=actual, sockets=tables, fds=fds(j.pid)))
                        c.require(c.inputs() == d['inventory'], 'input changed before bridge spawn')
                        return await run_installed_bridge(*args, **kwargs)
                    native = None
                    console_owner = None
                    teardown = False
                    def observe(descriptor, pid, argv):
                        nonlocal native, teardown, console_owner
                        c.require(descriptor is d and argv == specs['bridge']['argv'], 'wrong console invocation')
                        console = c.process(pid,specs['bridge'],parent=os.getpid(),console=True)
                        if console_owner is None:
                            console_owner = console
                        c.require(console == console_owner, 'console identity changed')
                        c.require(c.process(x.pid, specs['x'], parent=os.getpid()) == xfacts,
                                  'owned X identity changed at console checkpoint')
                        if native is None and (c.GATES/'DURING.ready').is_file():
                            native = native_owner(specs, j.pid)
                            record('NATIVE_PROCESS.json', native)
                        if not teardown and (c.GATES/'AFTER.ready').is_file():
                            c.require(native is not None, 'missing DURING channel evidence')
                            native_channels_absent(native, channel_owners(), sockets())
                            record('NATIVE_CHANNELS_ABSENT.json', dict(
                                lua_pid=native['lua']['pid'], lua_start=native['lua']['start_ticks'],
                                dosbox_pid=native['dosbox']['pid'], dosbox_start=native['dosbox']['start_ticks'],
                                fd3_inodes=native['fd3_pair']['inodes'], rmi_inodes=native['rmi_pair']['inodes']))
                            teardown = True
                        return console
                    def release_before(nonce):
                        c.require(c.process(j.pid, specs['jvm'], parent=os.getpid()) == jfacts and
                                  not os.path.lexists(c.GATES/'scenario.abort'), 'BEFORE release owner changed')
                        send_packet(writer, release_frame('BEFORE', nonce))
                    def release_during(nonce, observe_sdk, expected_sdk):
                        c.require(native is not None, 'missing first owner sample')
                        frame = release_frame('DURING', nonce, native['binding'])
                        end = time.monotonic() + 5
                        pid = consume_packet(writer, b'checked ' + frame, end)
                        argv = c.read(Path('/proc')/str(pid)/'cmdline', 4096).split(b'\0')
                        c.require(len(argv) == 8 and c.re.fullmatch(rb'[1-9][0-9]{0,5}', argv[-2]) and
                                  int(argv[-2]) <= 150_000, 'wrong checked verifier budget')
                        spec = c.command([c.PY, '-IB', c.INPUT/'effect_admission.py',
                            '--jvm-during', nonce, native['binding'], argv[-2].decode('ascii')],
                            {'LANG':'C.UTF-8'})
                        helper = c.process(pid, spec, parent=j.pid)
                        c.require(helper['parent'] == j.pid and
                                  fds(pid).get('0') == reader_link, 'wrong checked request owner')
                        exact_fd_owners(os.fstat(writer.fileno()).st_ino, channel_owners(),
                                        os.getpid(), str(writer.fileno()))
                        c.require(observe_sdk() == expected_sdk and native_owner(specs, j.pid) == native and
                                  c.process(j.pid, specs['jvm'], parent=os.getpid()) == jfacts and
                                  c.process(pid, spec, parent=j.pid) == helper and time.monotonic() < end and
                                  not os.path.lexists(c.GATES/'scenario.abort'), 'DURING release owner changed')
                        record('NATIVE_RELEASE_CHECK.json', native)
                        writer.settimeout(max(0, min(1, end - time.monotonic())))
                        send_packet(writer, frame)
                        c.require(time.monotonic() < end and not os.path.lexists(c.GATES/'scenario.abort'),
                                  'DURING commit expired or aborted')
                        send_packet(writer, b'commit ' + frame)
                        writer.shutdown(socket.SHUT_WR)
                    asyncio.run(qualify(d,c.PLAN,j,c.GATES,run_bridge,observe,exact_live_catalog,
                                        release_before,release_during))
                    c.require(teardown, 'missing native channel teardown checkpoint')
                finally:
                    writer.close()
                    finish_jvm(j)
        finally:
            finish_x(x, specs['x'], xfacts)
    after = sockets()
    c.require(not any(after[k] for k in ('udp','udp6','unix')) and all(r[3]=='06' and r[9]=='0'
              for k in ('tcp','tcp6') for r in after[k]) and not any(os.path.lexists(p) for p in (SOCKET,LOCK)),
              'final channel closure not established')
    c.AUTH.unlink(); wrong.unlink()
    c.require(c.inputs() == d['inventory'], 'final protected inputs changed')
    facts = terminal(c.GATES, jfacts, xfacts, native, console_owner)
    # This is deliberately not an end-to-end NORMAL result: the pinned host
    # does not expose the consuming Wait boundary to this harness.
    record('TERMINAL_PROJECTION.json',dict(guest=d['guest'],plan_sha256=digest,
           supervisor={k:ourselves[k] for k in ('pid','start_ticks')}, facts=facts))


if __name__ == '__main__':
    main()
