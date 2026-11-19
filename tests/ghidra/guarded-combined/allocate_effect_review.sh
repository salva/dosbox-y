#!/bin/bash
# Fresh seal-only allocation. No effect/start variant, no authority import.
set -euo pipefail
umask 077
[[ $# == 3 && $1 = /* && $2 = /* && $3 = /* && ! -e $1 && ! -L $1 ]]
out=$1 base=$2 patch=$3
D=(sudo -n docker --host unix:///var/run/docker.sock)
image=sha256:73b999393d07f2bf65a40373778a44dc9a6d54ad7718d29247d8ff9413c4d6a8
[[ $("${D[@]}" image inspect --format '{{.Id}}|{{.Os}}|{{.Architecture}}' "$image") == "$image|linux|amd64" ]]
[[ $(sha256sum "$base" | cut -d' ' -f1) == c16662d3d66a4064b46026d1b3ae6595e978a109e16d1e341044447f8fbfc6cc ]]
mkdir "$out"
sha256sum "$base" "$patch" > "$out/archives.sha256"
name=tea-effect-plan-$(cat /proc/sys/kernel/random/uuid)
id=$("${D[@]}" create --pull never --name "$name" --hostname combined-effect --network none --ipc private \
  --user 0:0 --cap-drop ALL --cap-add CHOWN --cap-add FOWNER --cap-add DAC_OVERRIDE --cap-add SETUID --cap-add SETGID --cap-add SETPCAP \
  --security-opt no-new-privileges "$image" /usr/bin/env -i PATH=/usr/bin:/bin LANG=C.UTF-8 /bin/bash /proof/combined-effect/seal.sh)
[[ $id =~ ^[a-f0-9]{64}$ ]]
printf '%s\n%s\n' "$id" "$name" | tee "$out/id-name"
"${D[@]}" inspect "$id" > "$out/created.json"
python3 - "$out/created.json" "$id" "$image" <<'PY'
import json,sys
path, ident, image = sys.argv[1:]; d, = json.load(open(path)); h = d['HostConfig']
assert (d['Id'], d['Image'], d['State']['Status']) == (ident,image,'created')
assert d['Config']['User']=='0:0' and d['Path']=='/usr/bin/env' and d['Args']==['-i','PATH=/usr/bin:/bin','LANG=C.UTF-8','/bin/bash','/proof/combined-effect/seal.sh']
assert h['NetworkMode']=='none' and h['IpcMode']=='private' and not h['PidMode'] and not h['UTSMode']
assert not (h['Privileged'] or d['Mounts'] or h['Devices'] or h['Binds'] or h['PortBindings'])
assert h['CapDrop']==['ALL'] and h['SecurityOpt']==['no-new-privileges']
assert {v.removeprefix('CAP_') for v in h['CapAdd']}=={'CHOWN','FOWNER','DAC_OVERRIDE','SETUID','SETGID','SETPCAP'}
PY
# Copy a verified inert archive, then normalize system overlay owner at ingress;
# only candidate staging/install inputs need original unprivileged ownership.
"${D[@]}" cp -a - "$id:/" < "$base"
"${D[@]}" cp -a - "$id:/" < "$patch"
printf '%s\n' "$id" > "$out/allocation"
tar -C "$out" --owner=0 --group=0 --mode=0444 -cf - allocation | "${D[@]}" cp -a - "$id:/proof/combined-effect/"
if timeout -k 5s 180s "${D[@]}" start -a "$id" > "$out/effect-plan.json" 2> "$out/seal.stderr"; then
    :
else
    status=$?
    # A timed-out attach does not contain the guest. Never recover by rerunning.
    printf 'seal attach failed (%s); exact allocation %s not normal\n' "$status" "$id" >&2
    timeout -k 2s 15s "${D[@]}" kill "$id" || :
    timeout -k 2s 10s "${D[@]}" inspect "$id" > "$out/contained.json" || :
    exit "$status"
fi
"${D[@]}" inspect "$id" > "$out/stopped.json"
[[ $("${D[@]}" inspect --format '{{.Id}}|{{.State.Status}}|{{.State.ExitCode}}' "$id") == "$id|exited|0" ]]
python3 - "$out/effect-plan.json" "$id" "$image" <<'PY'
import hashlib,json,sys
from pathlib import Path
p, ident, image = sys.argv[1:]; p=Path(p); assert 0 < p.stat().st_size <= 16*1024*1024
b=p.read_bytes(); d=json.loads(b)
assert (d['format'],d['guest'],d['image'])==('combined-effect-plan-v1',ident,image)
assert b==(json.dumps(d,sort_keys=True,separators=(',',':'),allow_nan=False)+'\n').encode()
print('INERT_EFFECT_PLAN',ident,hashlib.sha256(b).hexdigest(),len(d['inventory']))
PY
"${D[@]}" rm "$id"
