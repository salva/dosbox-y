"""One-shot combined controller. No shell, no relaunch, no cleanup by name."""
import asyncio
import os
from pathlib import Path
import secrets
import stat
import subprocess as sp
import sys
import time

sys.path.append(str(Path(__file__).parent))
import effect_contract as c
from effect_admission import admission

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


def helper(spec, payload=None):
    p = child(spec, stdin=sp.PIPE if payload is not None else sp.DEVNULL,
              stdout=sp.DEVNULL, stderr=sp.DEVNULL)
    try:
        p.communicate(payload, timeout=10)
        c.require(p.returncode == 0, 'X helper refused')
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


def native_owner(specs, jvm, x):
    raw = c.read(c.GATES/'NATIVE_OWNER.receipt', 96).decode('ascii')
    c.require(c.re.fullmatch(r'[1-9][0-9]{0,9} [1-9][0-9]{0,9} [1-9][0-9]{0,4}\n', raw), 'wrong native owner receipt')
    lp, dp, port = map(int, raw.split())
    lua = c.process(lp, specs['lua'], parent=jvm, lua_port=port)
    dos = c.process(dp, specs['dos'], parent=lp)
    ld, dd = fds(lp), fds(dp)
    t = sockets()
    listener(t, jvm)
    # Observe identity only; never open, read, or consume FD3.
    by_inode = {r[6]:r for r in t['unix']}
    match = c.re.fullmatch(r'socket:\[([0-9]+)\]', dd.get('3',''))
    c.require(match and match[1] in by_inode and by_inode[match[1]][4:6] == ['0001','03'], 'missing connected native FD3')
    record('NATIVE_PROCESS.json', dict(lua=lua, dosbox=dos, lua_fds=ld, dosbox_fds=dd, x_fds=fds(x), sockets=t))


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
    record('EFFECT_CLAIM.json', dict(plan_sha256=digest, supervisor_pid=os.getpid(), guest=d['guest']))
    record('SUPERVISOR.json', ourselves)
    from qualifier_checks import exact_live_catalog
    from effect_bridge import run_installed_bridge
    from combined_installed_sdk import qualify
    wrong = c.AUTH.with_name('.wrong-authority')
    for auth in (c.AUTH, wrong):
        with auth.open('xb'):
            pass
        spec = dict(specs['xauth'], argv=[*specs['xauth']['argv'][:-1],str(auth)])
        helper(spec, ('add :292 MIT-MAGIC-COOKIE-1 '+secrets.token_hex(16)+'\n').encode())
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
            for mode, auth in [('deny','/dev/null'),('deny',str(wrong)),('allow',str(c.AUTH))]:
                helper(dict(specs['xprobe'],argv=specs['xprobe']['argv']+[mode],env=dict(specs['xprobe']['env'],XAUTHORITY=auth)))
            xt = sockets()
            c.require(not any(xt[k] for k in xt if k != 'unix') and all(
                len(r) == 8 and r[7] in (str(SOCKET),'@'+str(SOCKET)) and
                'socket:['+r[6]+']' in fds(x.pid).values() for r in xt['unix']), 'unexpected X channels')
            record('X_AUTH.json', dict(process=xfacts, wrong_and_missing_denied=True, round_trip=True, channels=xt))
            with (c.GATES/'jvm.out').open('xb') as out:
                j = child(specs['jvm'],stdin=sp.DEVNULL,stdout=out,stderr=sp.STDOUT)
                try:
                    async def run_bridge(*args, **kwargs):
                        actual = c.process(j.pid,specs['jvm'],parent=os.getpid())
                        tables = sockets()
                        listener(tables,j.pid)
                        record('JVM_AND_LISTENER.json',dict(process=actual, sockets=tables, fds=fds(j.pid)))
                        c.require(c.inputs() == d['inventory'], 'input changed before bridge spawn')
                        return await run_installed_bridge(*args, **kwargs)
                    native_checked = False
                    def observe(descriptor, pid, argv):
                        nonlocal native_checked
                        if not native_checked and (c.GATES/'DURING.ready').is_file():
                            native_owner(specs, j.pid, x.pid)
                            native_checked = True
                        c.require(descriptor is d, 'wrong console descriptor object')
                        c.require(argv == specs['bridge']['argv'], 'unexpected console invocation')
                        return c.process(pid,specs['bridge'],parent=os.getpid(),console=True)
                    asyncio.run(qualify(d,c.PLAN,j,c.GATES,run_bridge,observe,exact_live_catalog))
                finally:
                    finish_jvm(j)
            for name in ('ACTIVE_CLIENT_REAP_CONSUMED.json','GUARDED_SEQUENCE.receipt','TOOL_CLOSED_NORMAL.receipt',
                         'PROJECT_CLOSED_NORMAL.receipt','MCP_CLOSED_NORMAL.receipt','FRONTEND_CLOSED_NORMAL.receipt'):
                c.require(bool(c.read(c.GATES/name,32768)), 'missing ordered closure: '+name)
        finally:
            finish_x(x, specs['x'], xfacts)
    after = sockets()
    c.require(not any(after[k] for k in ('udp','udp6','unix')) and all(r[3]=='06' and r[9]=='0'
              for k in ('tcp','tcp6') for r in after[k]) and not any(os.path.lexists(p) for p in (SOCKET,LOCK)),
              'final channel closure not established')
    c.AUTH.unlink(); wrong.unlink()
    c.require(c.inputs() == d['inventory'], 'final protected inputs changed')
    record('NORMAL.json',dict(guest=d['guest'],plan_sha256=digest,remaining_nonlisteners=after))


if __name__ == '__main__':
    main()
