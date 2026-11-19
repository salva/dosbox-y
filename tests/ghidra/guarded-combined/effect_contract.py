"""Combined successor's fixed execution contract and local process checks.

This module is not an allocator or a source of authority. The runtime entry
requires a separately supplied root-owned admission file, and the entire
candidate/loader closure must be unwritable by the guest UID before use.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import sys

R = Path('/tmp/guarded-combined')
JDK = Path('/opt/jdk-25.0.5+8')
CONTROL = Path('/proof/combined-effect')
PLAN = R / 'effect-plan.json'
PY = R / 'installed/bin/python'
INPUT = R / 'inputs'
GATES = R / 'receipts'
AUTH = R / 'run/.Xauthority'
IMAGE = 'sha256:73b999393d07f2bf65a40373778a44dc9a6d54ad7718d29247d8ff9413c4d6a8'
UID = 65534
CAP = 16 * 1024 * 1024
HEX = re.compile('[a-f0-9]{64}')
MUTABLE = ('home', 'java-home', 'native-home', 'native-run', 'native-tmp', 'project',
           'receipts', 'run', 'tmp', 'cache', 'settings', 'files')
IMMUTABLE = ('artifacts', 'consumer', 'drive', 'inputs', 'installed', 'mcp-modules',
             'runtime', 'session', 'wheelhouse', 'installed.sha256')
SYSTEM = tuple(map(Path, ('/usr', '/etc', '/lib', '/lib64', '/bin', '/sbin', '/var/lib/xkb', JDK)))
ABSENT = tuple(map(Path, ('/usr/lib/python312.zip',
                        '/usr/lib/python3.12/sitecustomize.py', '/usr/lib/python3/dist-packages/sitecustomize.py',
                        '/etc/ld.so.preload', '/var/run/docker.sock')))
BASE = dict(PATH='/usr/bin:/bin', LANG='C.UTF-8', HOME=str(R/'home'), TMPDIR=str(R/'tmp'),
            XDG_RUNTIME_DIR=str(R/'run'))
DISPLAY = dict(DISPLAY=':292', XAUTHORITY=str(AUTH))
BRIDGE = dict(BASE, PYTHONDONTWRITEBYTECODE='1', PYTHONNOUSERSITE='1', PYTHONSAFEPATH='1',
              GHIDRA_MCP_PIN_URL='1', GHIDRA_MCP_URL='http://127.0.0.1:8089',
              GHIDRA_MCP_REQUIRE_PROGRAM_SELECTORS='1', GHIDRA_DEBUGGER_TOOLS='0',
              GHIDRA_MCP_ALLOW_SCRIPTS='0', GHIDRA_MCP_FILE_ROOT=str(R/'files'))
LUA = R/'runtime/bin/lua5.4'
ENTRY = R/'runtime/share/dosbox-ghidra/lua/5.4/launch.lua'
CONFIG = R/'session/host.lua'
NATIVE = R/'runtime/bin/dosbox-x'
JVM_ENV = dict(BRIDGE, **DISPLAY, LD_LIBRARY_PATH='/usr/lib/x86_64-linux-gnu/pulseaudio',
               LUA_PATH=';'.join(str(R/p) for p in ('runtime/share/dosbox-ghidra/lua/5.4/?.lua',
                  'runtime/share/dosbox-x/lua/5.4/?.lua', 'mcp-modules/?.lua', 'mcp-modules/?/init.lua')),
               LUA_CPATH=str(R/'runtime/lib/dosbox-ghidra/lua/5.4/?.so'))


def require(value, error):
    if not value:
        raise ValueError(error + '; no replay')


def unique(pairs):
    result = {}
    for name, value in pairs:
        require(name not in result, 'duplicate descriptor key')
        result[name] = value
    return result


def encode(value):
    return (json.dumps(value, sort_keys=True, separators=(',', ':'), allow_nan=False)+'\n').encode()


def read(path, cap=CAP):
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as f:
        info = os.fstat(f.fileno())
        require(stat.S_ISREG(info.st_mode) and info.st_size <= cap, 'not bounded regular input: '+str(path))
        data = f.read(cap+1)
        require(len(data) <= cap, 'oversize input: '+str(path))
        return data


def load(path, cap=CAP):
    data = read(path, cap)
    value = json.loads(data, object_pairs_hook=unique)
    require(encode(value) == data, 'noncanonical JSON: '+str(path))
    return value, hashlib.sha256(data).hexdigest()


def protected(path, *, leaf=False):
    # /tmp is sticky and root-owned: the root-owned candidate root cannot be
    # renamed by UID 65534. No other writable ancestor is permitted.
    for part in (*reversed(path.parents), path):
        s = part.lstat()
        require(s.st_uid == 0 and (not s.st_mode & 0o022 or
                (part == Path('/tmp') and s.st_mode == stat.S_IFDIR | 0o1777)), 'mutable input: '+str(part))
        require(part == path or stat.S_ISDIR(s.st_mode), 'non-directory ancestor: '+str(part))
    if leaf:
        require(stat.S_ISREG(s.st_mode), 'not a protected regular file: '+str(path))


def inputs():
    """Inventory every candidate and system search tree, including link targets.

    This version refuses unbound link targets except kernel pseudo-paths used
    by the base distro for standard handles (not code/search roots).
    """
    rows = {}
    pending = [*SYSTEM, *(R/name for name in IMMUTABLE)]
    while pending:
        path = pending.pop()
        if str(path) in rows:
            continue
        s = path.lstat()
        m = s.st_mode
        if stat.S_ISLNK(m):
            require(s.st_uid == 0, 'mutable link: '+str(path))
            protected(path.parent)
            link = os.readlink(path)
            rows[str(path)] = [m, s.st_uid, s.st_gid, link]
            target = path.resolve(strict=False)
            if target.exists() and not target.is_relative_to('/proc') and not target.is_relative_to('/dev'):
                pending.append(target)
            elif not target.exists():
                # A missing target is part of the observed search state.
                rows[str(path)].append(str(target))
            continue
        protected(path)
        row = [m, s.st_uid, s.st_gid]
        rows[str(path)] = row
        if stat.S_ISDIR(m):
            try:
                pending.extend(path.iterdir())
            except PermissionError:
                row.append('inaccessible')
        elif stat.S_ISREG(m):
            try:
                with path.open('rb') as f:
                    row.append(hashlib.file_digest(f, 'sha256').hexdigest())
            except PermissionError:
                row.append('inaccessible')
        else:
            raise ValueError('unsupported input node: '+str(path))
    for path in ABSENT:
        require(not os.path.lexists(path), 'unexpected search input: '+str(path))
        existing = next(p for p in path.parents if p.exists())
        protected(existing.resolve(strict=True))
    return rows


def command(argv, env, cwd=R):
    return dict(argv=list(map(str, argv)), env=env, cwd=str(cwd))


def commands(classpath):
    return dict(
        supervisor=command([PY, '-IB', INPUT/'effect_supervisor.py', '--descriptor', PLAN], BASE),
        verifier=command([PY, '-IB', INPUT/'effect_admission.py', '--jvm-consume', PLAN], {'LANG':'C.UTF-8'}),
        verifier_recheck=command([PY, '-IB', INPUT/'effect_admission.py', '--jvm-recheck', PLAN], {'LANG':'C.UTF-8'}),
        x=command(['/usr/bin/Xvfb', ':292', '-screen', '0', '1280x900x24', '-auth', AUTH,
                   '-nolisten', 'tcp', '-noreset'], dict(BASE, **DISPLAY)),
        xauth=command(['/usr/bin/xauth', '-q', '-f', AUTH], BASE),
        xprobe=command([PY, '-ISB', INPUT/'effect_xprobe.py'], dict(BASE, **DISPLAY)),
        jvm=command([JDK/'bin/java', '-Djava.io.tmpdir='+str(R/'tmp'), '-Dapplication.cachedir='+str(R/'cache'),
                     '-Dapplication.settingsdir='+str(R/'settings'), '-Duser.home='+str(R/'java-home'),
                     '-Djava.awt.headless=false', '-Dghidra.install.dir='+str(R/'consumer'),
                     '-Ddosbox.lua='+str(LUA), '-Ddosbox.launch.entry='+str(ENTRY), '-Ddosbox.launch.config='+str(CONFIG),
                     '-cp', ':'.join(classpath), 'GuardedInstalledWitness', '--descriptor', PLAN], JVM_ENV),
        bridge=command([PY.with_name('bridge-mcp-ghidra'), '--project', 'combined'], BRIDGE, R/'project'),
        lua=command([LUA, ENTRY, CONFIG], dict({k:JVM_ENV[k] for k in ('DISPLAY','XAUTHORITY','HOME','PATH','LUA_PATH','LUA_CPATH','LD_LIBRARY_PATH')},
                    DOSBOX_VALIDATED_GUARD_ID='dosbox-selection-guard/1/ghidra-12.2')),
        dos=command([NATIVE, '-conf', R/'session/dosbox.conf', '-lua-driver-session', '-lua-driver-program', 'C:/TINY.COM'],
                    dict(HOME=str(R/'native-home'), TMPDIR=str(R/'native-tmp'), XDG_RUNTIME_DIR=str(R/'native-run'), **DISPLAY,
                         TERM='xterm', SDL_AUDIODRIVER='dummy', LUA_CPATH='', LUA_REPL_MCP_SESSION_FD='3',
                         LUA_REPL_MCP_ALLOCATION_GENERATION='1', LUA_PATH=';'.join(str(R/p) for p in
                           ('runtime/share/dosbox-x/lua/5.4/?.lua','mcp-modules/?.lua','mcp-modules/?/init.lua')),
                         LUA_REPL_MCP_LIMITS='{"input_bytes":1048576,"values_bytes":1048576,"diagnostic_bytes":65536,"max_depth":64,"worker_bytes":4194304,"response_bytes":16777216,"output_bytes":33554432}')))


def process(pid, spec, *, parent=None, console=False, lua_port=None):
    proc = Path('/proc') / str(pid)
    def fields():
        tail = (proc/'stat').read_text().rsplit(') ', 1)[1].split()
        require(tail[0] not in ('Z','X','x'), 'process not live')
        return int(tail[1]), tail[19]
    pp, start = fields()
    def nul(name):
        with (proc/name).open('rb') as f:
            data = f.read(131073)
        require(0 < len(data) <= 131072 and data.endswith(b'\0'), 'invalid process '+name)
        return data[:-1].decode().split('\0')
    argv = nul('cmdline')
    pairs = [s.split('=', 1) for s in nul('environ')]
    env = dict(pairs)
    require(len(env) == len(pairs), 'duplicate environment key')
    actual_env = dict(env)
    exe = (proc/'exe').resolve(strict=True)
    cwd = (proc/'cwd').resolve(strict=True)
    want = ([str(PY)] if console else []) + spec['argv']
    if lua_port is not None:
        remaining = env.pop('DOSBOX_STARTUP_REMAINING_MS', '')
        require(re.fullmatch('[1-9][0-9]{0,8}', remaining) and 0 < lua_port < 65536,
                'invalid launch-generated Lua parameters')
        want += ['127.0.0.1', str(lua_port)]
    require(argv == want and exe == Path(want[0]).resolve(strict=True) and env == spec['env'] and
            str(cwd) == spec['cwd'] and (parent is None or pp == parent) and
            (pp, start) == fields(), 'actual process identity mismatch pid='+str(pid))
    return dict(pid=pid, parent=pp, start_ticks=start, argv=argv, env=actual_env, exe=str(exe), cwd=str(cwd))


def guest():
    status = dict(line.split(':', 1) for line in Path('/proc/self/status').read_text().splitlines())
    require((os.getuid(), os.geteuid(), os.getgid(), os.getegid()) == (UID,)*4 and
            sorted(os.listdir('/sys/class/net')) == ['lo'] and not int(status['CapEff'],16) and
            status['NoNewPrivs'].strip() == '1' and not os.path.lexists('/var/run/docker.sock'), 'wrong guest')


def roots(*, fresh):
    for name in MUTABLE:
        p = R/name
        s = p.lstat()
        require((s.st_mode, s.st_uid, s.st_gid) == (stat.S_IFDIR | 0o700, UID, UID), 'wrong private root: '+str(p))
        require(not fresh or not any(p.iterdir()), 'nonempty runtime root: '+str(p))


def python_search():
    expected = ['/usr/lib/python312.zip','/usr/lib/python3.12','/usr/lib/python3.12/lib-dynload',
                str(R/'installed/lib/python3.12/site-packages')]
    require(sys.executable == str(PY) and sys.flags.isolated and sys.dont_write_bytecode and
            sys.path[:len(expected)] == expected and all(p == str(INPUT) for p in sys.path[len(expected):]),
            'wrong isolated Python startup')
    site = Path(expected[-1]); bindir = PY.parent
    for p in (site, bindir, Path(expected[1]), Path(expected[2])):
        require(not list(p.glob('*.pth')) and not list(p.glob('*.egg-link')) and
                not any(p.glob('sitecustomize*')) and not any(p.glob('usercustomize*')), 'Python startup hook')
    require(PY.with_name('bridge-mcp-ghidra').read_bytes().splitlines()[0] == b'#!'+os.fsencode(PY), 'wrong bridge shebang')
