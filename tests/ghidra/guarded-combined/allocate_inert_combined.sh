#!/usr/bin/env bash
# Allocate only a newly composed inert guest. This script has no run/admit mode.
set -euo pipefail
umask 077
[[ $# == 2 && $1 = /* && $2 = /* && -f $2 && ! -e $1 && ! -L $1 ]]
out=$1 ingress=$2
mkdir "$out"
D=(sudo -n docker --host unix:///var/run/docker.sock)
image=sha256:73b999393d07f2bf65a40373778a44dc9a6d54ad7718d29247d8ff9413c4d6a8
[[ $("${D[@]}" image inspect --format '{{.Id}}|{{.Os}}|{{.Architecture}}' "$image") == "$image|linux|amd64" ]]
name=tea-combined-seal-$(cat /proc/sys/kernel/random/uuid)
sha256sum "$ingress" | tee "$out/ingress.sha256"
id=$("${D[@]}" create --pull never --name "$name" --network none --ipc private \
    --cap-drop ALL --security-opt no-new-privileges --user 65534:65534 --hostname combined-seal \
    "$image" /usr/bin/env -i PATH=/usr/bin:/bin LANG=C.UTF-8 /bin/bash /proof/combined-install/seal.sh)
[[ $id =~ ^[a-f0-9]{64}$ ]]
printf '%s\n%s\n' "$id" "$name" | tee "$out/id-name"
"${D[@]}" inspect "$id" > "$out/inspect.json"
python3 - "$out/inspect.json" "$id" "$name" "$image" <<'PY'
import json, sys
path, ident, name, image = sys.argv[1:]
d, = json.load(open(path)); c, h, s = (d[k] for k in ('Config','HostConfig','State'))
assert (d['Id'], d['Name'], d['Image'], s['Status']) == (ident, '/'+name, image, 'created')
assert c['User']=='65534:65534' and h['CapDrop']==['ALL'] and h['SecurityOpt']==['no-new-privileges']
assert h['NetworkMode']=='none' and h['IpcMode']=='private' and h['PidMode']==''
assert not (h['Privileged'] or d['Mounts'] or h['Binds'] or h['PortBindings'] or h['CapAdd'] or h['Devices'])
assert d['Path']=='/usr/bin/env' and d['Args']==['-i','PATH=/usr/bin:/bin','LANG=C.UTF-8','/bin/bash','/proof/combined-install/seal.sh']
PY
# No automatic cleanup on uncertainty. All subsequent commands take only this ID.
"${D[@]}" cp -a - "$id:/" < "$ingress"
# Bind a per-allocation nonce outside the candidate tree, before starting.
printf '%s\n' "$id" > "$out/guest-id"
tar -C "$out" --owner=65534 --group=65534 -cf - guest-id | "${D[@]}" cp -a - "$id:/proof/combined-install/"
"${D[@]}" start -a "$id" | tee "$out/guest.log"
[[ $("${D[@]}" inspect --format '{{.Id}}|{{.State.Status}}|{{.State.ExitCode}}' "$id") == "$id|exited|0" ]]
# Export exactly one stopped regular file; do not extract a guest archive.
"${D[@]}" cp "$id:/tmp/guarded-combined/ingress.json" - | python3 -c '
import sys,tarfile
with tarfile.open(fileobj=sys.stdin.buffer,mode="r|") as t:
    m=t.next()
    if m.name!="ingress.json" or not m.isreg() or m.mode!=0o400 or not 0<m.size<=8_000_000:
        raise ValueError("unexpected export")
    data=t.extractfile(m).read()
    if len(data)!=m.size or t.next() is not None: raise ValueError("not one complete file")
    sys.stdout.buffer.write(data)
' > "$out/ingress.json"
sha=$(sha256sum "$out/ingress.json"); sha=${sha%% *}
grep -Fx "COMBINED_INERT $id $sha" "$out/guest.log"
"${D[@]}" rm "$id"
