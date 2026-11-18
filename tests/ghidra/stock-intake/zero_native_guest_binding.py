"""Generate the guest loader closure and ensure admitted console startup paths."""
import json
from pathlib import Path
import subprocess
import sys

p = json.loads(Path(sys.argv[1]).read_bytes())['paths']
java = Path(p['java']).resolve()
lib = Path(p['native_libs'])
stdlib = Path('/usr/lib/python3.12')
fontconfig = Path('/usr/lib/x86_64-linux-gnu/libfontconfig.so.1')
font_dirs = (Path('/etc/fonts'), Path('/usr/share/fontconfig/conf.avail'), Path('/usr/share/fonts'))
for directory in font_dirs:
    if not directory.is_dir() or directory.resolve(strict=True) != directory:
        raise ValueError(f'missing or noncanonical font directory: {directory}')
    for link in (f for f in directory.rglob('*') if f.is_symlink()):
        target = link.resolve(strict=True)
        if not target.is_file() or not any(target.is_relative_to(root) for root in font_dirs):
            raise ValueError(f'font link target outside inventoried files: {link}')
if not fontconfig.is_symlink() or fontconfig.resolve(strict=True) != fontconfig.with_name('libfontconfig.so.1.12.1'):
    raise ValueError('wrong staged fontconfig SONAME target')
files = [Path(x) for x in ('/usr/bin/Xvfb', '/usr/bin/xauth', '/usr/bin/xkbcomp', '/proof/x-client', '/usr/bin/python3.12')]
files += [java, java.parent/'javac', java.parent.parent/'lib/libawt_xawt.so', lib/'libXtst.so.6']
files += [fontconfig, java.parent.parent/'lib/libfontmanager.so']
files += sorted((stdlib/'lib-dynload').glob('*.so'))
files += sorted(Path(p['python']).parent.parent.glob('lib/python3.12/site-packages/**/*.so'))
roots = {stdlib, Path('/usr/bin/xauth'), Path('/usr/bin/xkbcomp'), Path('/usr/share/X11/xkb'), Path('/proof/x-client'),
         Path('/proof/report.py'), Path('/proof/ZeroNativeFontProbe.java'), *font_dirs}
# Inventory requires canonical roots. Bind the SONAME lookup itself via the
# containing directory (not just the final library bytes returned by ldd).
roots.add(fontconfig.parent)
env = {'LC_ALL': 'C', 'LD_LIBRARY_PATH': str(lib)+':'+str(java.parent.parent/'lib/server')}
installed = Path(p['python']).parent.parent
for file in files:
    output = subprocess.check_output(['/usr/bin/ldd', str(file)], env=env, text=True)
    for line in output.splitlines():
        parts = line.split()
        if not parts or line.strip() == 'statically linked' or parts[0].startswith('linux-vdso.so'):
            continue
        path = Path(parts[2] if len(parts) >= 3 and parts[1] == '=>' else parts[0])
        if not path.is_absolute():
            raise ValueError(f'unresolved loader input: {file}: {line}')
        path = path.resolve(strict=True)
        if not path.is_relative_to(java.parent.parent) and not path.is_relative_to(installed) and not path.is_relative_to(lib.parents[2]):
            roots.add(path)
print(json.dumps(sorted(map(str, roots))))
