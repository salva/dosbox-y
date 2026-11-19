"""Inert combined ingress seal. No admission token or effect entry is recognized."""
import hashlib
import json
import os
from pathlib import Path
import stat
import sys

R = Path('/tmp/guarded-combined')
JDK = Path('/opt/jdk-25.0.5+8')
IN = Path('/proof/combined-install')
PLAN = R / 'ingress.json'
INPUTS = ('artifacts', 'consumer', 'drive', 'inputs', 'installed', 'mcp-modules',
          'runtime', 'session', 'wheelhouse', 'installed.sha256')
EMPTY = ('home', 'java-home', 'native-home', 'native-run', 'native-tmp',
         'project', 'receipts', 'run', 'tmp')


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def encode(value):
    return (json.dumps(value, sort_keys=True, separators=(',', ':')) + '\n').encode()


def inventory(paths, *, owner=False):
    rows = {}

    def visit(path):
        before = path.lstat()
        mode = before.st_mode
        if mode & 0o6000 or (owner and before.st_uid != 65534):
            raise ValueError(f'unsafe owner/mode: {path}')
        row = {'mode': mode}
        if stat.S_ISLNK(mode):
            row['link'] = os.readlink(path)
        elif stat.S_ISREG(mode):
            row['sha256'] = sha(path)
        elif not stat.S_ISDIR(mode):
            raise ValueError(f'unsupported node: {path}')
        if owner:
            row.update(uid=before.st_uid, gid=before.st_gid)
        rows[str(path)] = row
        if stat.S_ISDIR(mode):
            for child in sorted(path.iterdir()):
                visit(child)
    for path in paths:
        visit(path)
    return rows


def private_directory(path):
    info = path.lstat()
    if info.st_mode != stat.S_IFDIR | 0o700 or (info.st_uid, info.st_gid) != (65534, 65534):
        raise ValueError(f'not a private owned directory: {path}')


def kernel_gate():
    status = dict(line.split(':', 1) for line in Path('/proc/self/status').read_text().splitlines())
    if ((os.getuid(), os.getgid()) != (65534, 65534) or
            sorted(os.listdir('/sys/class/net')) != ['lo'] or
            int(status['CapEff'], 16) or status['NoNewPrivs'].strip() != '1' or
            os.path.lexists('/var/run/docker.sock')):
        raise ValueError('not the isolated combined guest')
    if (Path('/proc/net/tcp').read_text().count('\n') != 1 or
            Path('/proc/net/tcp6').read_text().count('\n') != 1 or
            Path('/proc/net/unix').read_text().count('\n') != 1):
        raise ValueError('unexpected guest sockets before seal')


def plan(guest):
    kernel_gate()
    private_directory(R)
    allowed = set(INPUTS + EMPTY)
    present = {p.name for p in R.iterdir()}
    if present not in (allowed, allowed | {PLAN.name}):
        raise ValueError('unexpected combined namespace inventory')
    for name in EMPTY:
        path = R / name
        private_directory(path)
        if any(path.iterdir()):
            raise ValueError(f'nonempty future runtime directory: {path}')
    parser = R / 'inputs/admission.py'
    python = R / 'installed/bin/python'
    if Path(__file__) != parser or Path(sys.executable) != python or sys.version_info[:2] != (3, 12):
        raise ValueError('wrong adjacent parser or interpreter')
    owner_paths = [R / name for name in INPUTS]
    owner_paths += [JDK, IN]
    inputs = inventory(owner_paths, owner=True)
    # Host supplies the exact overlay pathname ledger; modes and bytes are
    # independently seen here after Docker copy, before any candidate effects.
    overlay_names = json.loads((IN / 'overlay-paths.json').read_bytes())
    if overlay_names != sorted(set(overlay_names)) or any(
            not Path(p).is_absolute() or str(Path(p)) != p or '..' in Path(p).parts
            or not p.startswith(('/usr/', '/etc/', '/var/')) for p in overlay_names):
        raise ValueError('invalid overlay pathname ledger')
    for p in overlay_names:
        if Path(p).is_dir() and not Path(p).is_symlink():
            raise ValueError(f'expected overlay leaf: {p}')
    overlay = inventory(map(Path, overlay_names))
    if os.path.lexists('/usr/lib/python3.12/sitecustomize.py'):
        raise ValueError('distro startup hook present')
    launcher = R / 'installed/bin/bridge-mcp-ghidra'
    if launcher.read_bytes().splitlines()[0] != b'#!' + os.fsencode(python):
        raise ValueError('incorrect console shebang')
    jars = sorted(str(p) for p in (R / 'consumer/Ghidra').rglob('*.jar') if p.is_file())
    classes = R / 'inputs/classes'
    if not jars or not (classes / 'GuardedInstalledWitness.class').is_file():
        raise ValueError('absent combined classes or installed JARs')
    cp = ':'.join([str(classes), *jars])
    display, authority = ':292', str(R / 'run/.Xauthority')
    java_env = dict(PATH='/usr/bin:/bin', LANG='C.UTF-8', HOME=str(R/'home'),
                    DISPLAY=display, XAUTHORITY=authority,
                    LD_LIBRARY_PATH='/usr/lib/x86_64-linux-gnu/pulseaudio',
                    LUA_PATH=';'.join(str(R/p) for p in (
                        'runtime/share/dosbox-ghidra/lua/5.4/?.lua',
                        'runtime/share/dosbox-x/lua/5.4/?.lua',
                        'mcp-modules/?.lua', 'mcp-modules/?/init.lua')),
                    LUA_CPATH=str(R/'runtime/lib/dosbox-ghidra/lua/5.4/?.so'))
    java = [str(JDK/'bin/java'), '-Duser.home='+str(R/'java-home'),
            '-Djava.io.tmpdir='+str(R/'tmp'),
            '-Ddosbox.lua='+str(R/'runtime/bin/lua5.4'),
            '-Ddosbox.launch.entry='+str(R/'runtime/share/dosbox-ghidra/lua/5.4/launch.lua'),
            '-Ddosbox.launch.config='+str(R/'session/host.lua'),
            '-cp', cp, 'GuardedInstalledWitness', '--descriptor', str(PLAN)]
    return dict(format='combined-inert-ingress-v1', guest=guest, effect_entry='refused',
                paths=dict(supervisor_python=str(python), parser=str(parser)),
                python_search=sys.path, inputs=inputs, overlay=overlay,
                display=display, xauthority=authority,
                refused_jvm=dict(argv=java, env=java_env, cwd=str(R)),
                refused_bridge=dict(argv=[str(launcher)], cwd=str(R),
                    env=dict(GHIDRA_MCP_PIN_URL='1', GHIDRA_MCP_URL='http://127.0.0.1:8089')))


def verify(path, guest, expected=None):
    if path != PLAN or not path.is_file() or path.is_symlink() or path.stat().st_size > 8_000_000:
        raise ValueError('not the combined inert descriptor')
    data = path.read_bytes()
    if expected is not None and data != expected:
        raise ValueError('descriptor substitution')
    if data != encode(plan(guest)):
        raise ValueError('combined ingress identity mismatch')


def main(args):
    if len(args) != 2 or args[0] != '--seal' or len(args[1]) != 64 or any(c not in '0123456789abcdef' for c in args[1]):
        raise ValueError('seal only; no descriptor admission or effects')
    guest = args[1]
    encoded = encode(plan(guest))
    with PLAN.open('xb') as output:
        output.write(encoded)
    PLAN.chmod(0o400)
    verify(PLAN, guest, encoded)
    for wrong_path, wrong_id, wrong_bytes, label in (
        (R/'zero-native-offline-plan.json', guest, encoded, 'foreign descriptor path'),
        (PLAN, '0'*64 if guest != '0'*64 else '1'*64, encoded, 'stale allocation'),
        (PLAN, guest, encoded + b' ', 'descriptor substitution'),
        (PLAN, guest, encoded.replace(b'"cwd":"/tmp/guarded-combined"', b'"cwd":"/"'), 'cwd substitution'),
    ):
        try:
            verify(wrong_path, wrong_id, wrong_bytes)
        except ValueError as error:
            print(f'REFUSED {label}: {error}', flush=True)
        else:
            raise AssertionError(f'accepted {label}')
    launcher = R / 'installed/bin/bridge-mcp-ghidra'
    prior_mode = stat.S_IMODE(launcher.stat().st_mode)
    try:
        launcher.chmod(prior_mode ^ stat.S_IXUSR)
        try:
            verify(PLAN, guest, encoded)
        except ValueError as error:
            print(f'REFUSED altered installed launcher mode: {error}', flush=True)
        else:
            raise AssertionError('accepted altered installed launcher mode')
    finally:
        launcher.chmod(prior_mode)
    verify(PLAN, guest, encoded)
    print('COMBINED_INERT', guest, sha(PLAN), flush=True)


if __name__ == '__main__':
    main(sys.argv[1:])
