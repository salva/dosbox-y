"""Author-review candidate: one private zero-native installed qualification."""
import asyncio
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import time

import admission as a
from admission_verify import verify
from qualifier_checks import exact_live_catalog, require_marker
from qualifier_process import run_installed_bridge
from runtime_replies import application, identity


def put(gates, name, value):
    with (gates / (name + '.json')).open('x') as f:
        json.dump({'monotonic_ns': time.monotonic_ns(), 'value': value}, f)


def require_wrong_selector(result, selector):
    if len(result.content) != 1 or result.content[0].type != 'text':
        raise ValueError('wrong selector did not return a single refusal')
    text = result.content[0].text
    try:
        body = json.loads(text, object_pairs_hook=a.unique)
    except json.JSONDecodeError:
        if not result.isError:
            raise ValueError('wrong selector returned non-error text')
        message = text
    else:
        message = body.get('error') if type(body) is dict else None
    if type(message) is not str or 'Program not found: ' + selector not in message:
        raise ValueError('wrong selector did not receive the named program refusal')


def observe_installed(d, pid, command):
    p = d['paths']
    proc = Path('/proc') / str(pid)
    def nul(name):
        return (proc / name).read_bytes().decode().rstrip('\0').split('\0')
    argv = nul('cmdline')
    env = dict(entry.split('=', 1) for entry in nul('environ'))
    exe = (proc / 'exe').resolve(strict=True)
    if argv != [p['python'], *command] or exe != Path(p['python']).resolve() or env != d['environment'] or (proc / 'cwd').resolve(strict=True) != Path(p['project']):
        raise ValueError('live installed launcher process identity mismatch')
    return {'pid': pid, 'argv': argv, 'exe': str(exe), 'start_ticks': (proc / 'stat').read_text().rsplit(')', 1)[1].split()[19]}


async def qualify(d, descriptor, jvm, gates):
    async def gate(name):
        async with asyncio.timeout(90):
            while not (gates / (name + '.ready')).exists():
                if jvm.poll() is not None:
                    raise RuntimeError('JVM exited before ' + name)
                await asyncio.sleep(.1)
        return json.loads((gates / ('ROUTE_' + name.upper() + '.receipt')).read_bytes(), object_pairs_hook=a.unique)

    before = await gate('before')
    root = Path(d['paths']['project']).parent
    if (before['pid'], before['locator'], before['url'], before['address']) != (jvm.pid, str(root / 'project/combined'), d['environment']['GHIDRA_MCP_URL'], '0000:0000') or not before['start']:
        raise ValueError('wrong owning JVM endpoint/project/fixture')
    a.verify(d)
    selected = {'program': '/routing.com', 'address': '0000:0000'}
    missing = '/absent-' + before['nonce'] + '.com'
    seed = 'Owned seed ' + before['nonce']
    written = 'Owned write ' + before['nonce']
    expected = d['catalog']

    async def operation(client, observe):
        put(gates, 'INITIALIZE', (await client.initialize()).model_dump(mode='json'))
        actual = observe()
        put(gates, 'ACTIVE_CLIENT', actual)
        async def raw(tag, tool, args):
            result = await client.call_tool(tool, args)
            put(gates, tag, {'tool': tool, 'args': args, 'result': result.model_dump(mode='json')})
            return result
        async def call(tag, tool, args):
            return application(await raw(tag, tool, args))
        await call('GROUP', 'load_tool_group', {'group': 'all'})
        tools = await client.list_tools()
        put(gates, 'LIVE_CATALOG', tools.model_dump(mode='json'))
        exact_live_catalog(tools, Path(expected['path']), expected['sha256'])
        async def routed(tag):
            identity(await call(tag+'-instance', 'list_instances', {}),
                     await call(tag+'-project', 'get_project_info', {}),
                     await call(tag+'-debugger', 'debugger_status', {}), root, jvm.pid, False)
        async def comment(tag, marker):
            require_marker(await call(tag, 'get_comment', selected), address=before['address'], marker=marker)
        await routed('BEFORE')
        data = await call('BEFORE-bytes', 'read_memory', dict(selected, length=5))
        if data.get('length') != 5 or data.get('hex') != 'b83412ebfe':
            raise ValueError('wrong exact imported bytes')
        await comment('BEFORE-seed', seed)
        require_wrong_selector(await raw('NEGATIVE-selector', 'get_comment', dict(selected, program=missing)), missing)
        body = await call('BEFORE-write', 'set_comment', dict(selected, comment=written, type='plate', dry_run=False))
        if body.get('status') != 'success':
            raise ValueError('marker write did not report success')
        await comment('BEFORE-readback', written)
        await call('BEFORE-save', 'save_program', {'program': selected['program']})
        (gates/'before.go').touch(exist_ok=False)
        after = await gate('after')
        if before != after or (gates/'FIXTURE_WRITE_CONFIRMED.receipt').read_text() != written:
            raise ValueError('same owning JVM fixture write not confirmed')
        await routed('AFTER')
        await comment('AFTER-readback', written)
        if observe() != actual:
            raise ValueError('active bridge process changed')
        return actual

    with (gates/'active-client.stderr').open('xb') as err:
        actual, reap = await run_installed_bridge(d, descriptor, operation, err,
                                                 installed_launcher=True,
                                                 observe=lambda pid, cmd: observe_installed(d, pid, cmd))
    if actual['pid'] != reap['pid']:
        raise ValueError('wait did not bind active bridge process')
    put(gates, 'ACTIVE_CLIENT_REAP', dict(reap, nonce=before['nonce'], start_ticks=actual['start_ticks']))
    (gates/'after.go').touch(exist_ok=False)


def main():
    descriptor = a.arguments(sys.argv[1:])
    if descriptor.name != 'zero-native-reviewed-descriptor.json' or descriptor.stat().st_mode & 0o222:
        raise ValueError('requires distinct read-only reviewed descriptor, not offline plan')
    d = a.load(descriptor)
    p = d['paths']; env = d['environment']; gates = Path(p['gates']); root = gates.parent
    if p['supervisor'] != str(Path(__file__).resolve()) or sys.executable != p['python'] or dict(os.environ) != env:
        raise ValueError('wrong supervisor/environment')
    status = dict(line.split(':', 1) for line in Path('/proc/self/status').read_text().splitlines())
    if ((os.getuid(), os.getgid()) != (65534, 65534) or sorted(os.listdir('/sys/class/net')) != ['lo'] or
            int(status['CapEff'], 16) or status['NoNewPrivs'].strip() != '1' or Path('/var/run/docker.sock').exists()):
        raise ValueError('not the private unprivileged guest')
    verify(d, descriptor)
    display = env['DISPLAY']
    if not display.startswith(':') or not display[1:].isascii() or not display[1:].isdigit():
        raise ValueError('not a local display number')
    socket = Path('/tmp/.X11-unix') / ('X' + display[1:])
    lock = Path('/tmp') / ('.X' + display[1:] + '-lock')
    auth = Path(env['HOME']) / '.Xauthority'
    if any(os.path.lexists(path) for path in (socket, lock, auth)):
        raise ValueError('existing X endpoint or authority; no adoption')
    launcher = Path(p['python']).with_name('bridge-mcp-ghidra')
    if str(launcher) not in d['manifest'] or launcher.read_bytes().splitlines()[0] != b'#!' + os.fsencode(p['python']):
        raise ValueError('wrong installed console script')
    put(gates, 'ZERO_NATIVE_MODE', {'descriptor_sha256': a.digest(descriptor.read_bytes())})
    fd = os.open(auth, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    os.close(fd)
    subprocess.run(['/usr/bin/xauth', '-q', '-f', str(auth)], env=env,
                   input=f'add {display} MIT-MAGIC-COOKIE-1 {secrets.token_hex(16)}\n', text=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    for name in ('tmp', 'cache', 'settings'):
        (root/name).mkdir(mode=0o700)
    props = ['-Djava.io.tmpdir='+str(root/'tmp'), '-Dapplication.cachedir='+str(root/'cache'), '-Dapplication.settingsdir='+str(root/'settings')]
    command = [p['java'], *props, '-Duser.home='+p['java_home'], '-Djava.awt.headless=false', '-Dghidra.install.dir='+p['consumer'],
               '-Downed.zero.native=true', '-cp', a.classpath([p['java_classes']]+d['classpath']), 'CombinedInstalledWitness', '--descriptor', str(descriptor)]
    with (gates/'xvfb.out').open('xb') as xlog, (gates/'jvm.out').open('xb') as jlog:
        x = subprocess.Popen([p['xvfb'], display, '-screen', '0', '1280x900x24', '-auth', str(auth), '-nolisten', 'tcp', '-noreset'], env=env, stdout=xlog, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 10
            while not socket.is_socket() or not lock.is_file():
                if x.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError('named X server failed to become ready')
                time.sleep(.05)
            if int(lock.read_text()) != x.pid or socket.stat().st_uid != os.getuid():
                raise RuntimeError('X endpoint ownership mismatch')
            j = subprocess.Popen(command, env=env, cwd=p['project'], stdout=jlog, stderr=subprocess.STDOUT)
            try:
                put(gates, 'JVM_SPAWN', {'pid': j.pid, 'command': command})
                asyncio.run(qualify(d, descriptor, j, gates))
            finally:
                if not (gates/'after.go').exists():
                    (gates/'scenario.abort').touch(exist_ok=False)
                try:
                    code = j.wait(timeout=45)
                except subprocess.TimeoutExpired:
                    put(gates, 'JVM_CONTAINMENT_UNKNOWN', j.pid)
                    j.kill()
                    code = j.wait()
                put(gates, 'JVM_EXITED', {'pid': j.pid, 'code': code})
            consumed = gates/'ACTIVE_CLIENT_REAP_CONSUMED.json'
            if code or not consumed.is_file() or (gates/'ACTIVE_CLIENT_REAP.json').exists():
                raise RuntimeError('owning JVM did not consume permit and exit normally')
            actual = json.loads((gates/'ACTIVE_CLIENT.json').read_bytes(), object_pairs_hook=a.unique)['value']
            permit = json.loads(consumed.read_bytes(), object_pairs_hook=a.unique)['value']
            if (actual['pid'], actual['start_ticks']) != (permit['pid'], permit['start_ticks']):
                raise RuntimeError('consumed permit does not bind observed client')
            for name in ('TOOL_CLOSED_NORMAL', 'PROJECT_CLOSED_NORMAL', 'MCP_CLOSED_NORMAL', 'FRONTEND_CLOSED_NORMAL'):
                if not (gates/(name+'.receipt')).is_file():
                    raise RuntimeError('missing closure: '+name)
        finally:
            if x.poll() is None:
                x.terminate()
            try:
                code = x.wait(timeout=15)
            except subprocess.TimeoutExpired:
                put(gates, 'XVFB_CONTAINMENT_UNKNOWN', x.pid)
                x.kill()
                code = x.wait()
            put(gates, 'XVFB_EXITED', {'pid': x.pid, 'code': code})
    if code != 0 or os.path.lexists(socket) or os.path.lexists(lock):
        raise RuntimeError('Xvfb did not exit normally')
    auth.unlink()
    a.verify(d)


if __name__ == '__main__':
    main()
