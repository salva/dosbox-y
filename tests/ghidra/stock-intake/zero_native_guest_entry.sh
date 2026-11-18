#!/usr/bin/env bash
set -euo pipefail
[[ $(id -u):$(id -g) == 65534:65534 && $(ls /sys/class/net) == lo && $(wc -l </proc/net/route) == 1 ]]
[[ ! -e /var/run/docker.sock && ! -w /proof && -w /tmp && $(stat -f -c %T /tmp) == tmpfs ]]
grep -Eq '^CapEff:[[:space:]]+0+$' /proc/self/status
grep -Eq '^NoNewPrivs:[[:space:]]+1$' /proc/self/status
while read -r n outer; do [[ $(readlink "/proc/self/ns/$n") != "$outer" ]]; done < /proof/outer.txt
if [[ ${1-} != report ]]; then
 for n in /proc/net/tcp /proc/net/tcp6 /proc/net/udp /proc/net/udp6; do [[ $(wc -l < "$n") == 1 ]]; done
 [[ ! -e /tmp/.X292-lock && ! -e /tmp/.X11-unix/X292 ]]
fi
export LC_ALL=C.UTF-8 PYTHONDONTWRITEBYTECODE=1 PIP_CONFIG_FILE=/dev/null
c=/tmp/qualification
case ${1-} in
 compose)
  (cd /proof/exact20; sha256sum -c ../exact20.sha256)
  /usr/bin/python3.12 -B /proof/exact20/prepare_reviewed.py /proof/pin.json "$c" --nonpublishing
  "$c/installed/bin/python" -B /proof/binding.py "$c/offline-plan.json" > "$c/closure.json"
  chmod 400 "$c/closure.json"
  "$c/installed/bin/python" -B - "$c" <<'PY'
import json, subprocess, sys
from pathlib import Path
c = Path(sys.argv[1])
d = json.loads((c/'offline-plan.json').read_bytes())
env = d['environment'].copy()
for name in ('DISPLAY', 'XAUTHORITY'):
    env.pop(name, None)
subprocess.run([d['paths']['java'], '-Djava.awt.headless=true',
                '-Duser.home='+d['paths']['java_home'], '/proof/ZeroNativeFontProbe.java'],
               cwd=c, env=env, check=True, timeout=25)
PY
  "$c/installed/bin/python" -B /proof/src/stock-intake/prepare_zero_native.py "$c" "$c/closure.json"
  "$c/installed/bin/python" -B "$c/zero-native-inputs/admission_verify.py" --descriptor "$c/zero-native-offline-plan.json"
  "$c/installed/bin/python" -B - "$c" <<'PY'
import sys
from pathlib import Path
c=Path(sys.argv[1]);sys.path.insert(0,str(c/'zero-native-inputs'))
import admission as a
from zero_native_supervisor import verify_console_search_path
plan=a.load(c/'zero-native-offline-plan.json')
verify_console_search_path(plan,c/'installed/bin/bridge-mcp-ghidra')
assert not list((c/'receipts').iterdir())
print('COMPOSITION PASS; no installed app, bridge or X effects')
PY
 ;;
 run)
  [[ $# == 2 && $2 =~ ^[0-9a-f]{64}$ ]]
  umask 077
  mkdir /tmp/accepted
  p=/tmp/accepted/zero-native-reviewed-descriptor.json
  head -c 8000001 > "$p"
  [[ $(wc -c < "$p") -le 8000000 ]]
  printf '%s  %s\n' "$2" "$p" | sha256sum -c
  cmp "$p" "$c/zero-native-offline-plan.json"
  chmod 400 "$p"; chmod 500 /tmp/accepted
  "$c/installed/bin/python" -B - "$p" <<'PY'
import json, os, sys
p=sys.argv[1]
with open(p) as f: d=json.load(f)
exe=d['paths']['python']
os.execve(exe,[exe,'-B',d['paths']['supervisor'],'--descriptor',p],d['environment'])
PY
 ;;
 report)
  [[ $# == 1 ]]
  /usr/bin/python3.12 -I -B /proof/report.py
 ;;
 *) exit 2;;
esac
