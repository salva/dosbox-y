#!/usr/bin/env bash
# Inert install only. Never executes the installed console or candidate application.
set -euo pipefail
umask 077
r=/tmp/guarded-combined
[[ $(id -u):$(id -g) == 65534:65534 && $(ls /sys/class/net) == lo ]]
grep -Eq '^CapEff:[[:space:]]+0+$' /proc/self/status
grep -Eq '^NoNewPrivs:[[:space:]]+1$' /proc/self/status
[[ ! -e /var/run/docker.sock && ! -L $r ]]
case ${1-} in
    '') mkdir "$r" "$r/home" ;;
    combined)
        [[ -d $r && -O $r && -d $r/home && ! -L $r/home ]]
        [[ ! -e $r/installed && ! -L $r/installed && ! -e $r/installed.sha256 ]]
        ;;
    *) exit 2 ;;
esac
mkdir "$r/tmp"
export HOME=$r/home TMPDIR=$r/tmp
export PIP_CONFIG_FILE=/dev/null PYTHONNOUSERSITE=1 PYTHONDONTWRITEBYTECODE=1
cd /proof/combined-install
sha256sum -c wheels.sha256
[[ ! -e /usr/lib/python3.12/sitecustomize.py && ! -L /usr/lib/python3.12/sitecustomize.py ]]
/usr/bin/python3.12 -I -m venv --copies "$r/installed"
p=$r/installed/bin/python
"$p" -I -m pip --isolated --disable-pip-version-check install --no-compile --no-index --only-binary=:all: --find-links wheels wheels/ghidra_mcp_bridge-7.0.0-py3-none-any.whl
"$p" -I -m pip --isolated --disable-pip-version-check check
"$p" -I - "$r" <<'PY'
import hashlib, importlib.metadata, importlib.util, json, pathlib, sys
root = pathlib.Path(sys.argv[1]) / 'installed'
launcher = root / 'bin/bridge-mcp-ghidra'
assert sys.version_info[:2] == (3, 12) and pathlib.Path(sys.prefix) == root
assert launcher.read_bytes().splitlines()[0] == b'#!' + str(root/'bin/python').encode()
assert not any('dist-packages' in x or '/proof' in x for x in sys.path)
assert 'sitecustomize' not in sys.modules
spec = importlib.util.find_spec('bridge_mcp_ghidra')
assert pathlib.Path(spec.origin).is_relative_to(root)
assert importlib.metadata.version('ghidra-mcp-bridge') == '7.0.0'
print(json.dumps(dict(python=sys.version, search=sys.path, bridge=spec.origin,
    launcher=str(launcher), sha256=hashlib.sha256(launcher.read_bytes()).hexdigest()), sort_keys=True))
PY
find "$r/installed" -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > "$r/installed.sha256"
sha256sum "$r/installed.sha256"
