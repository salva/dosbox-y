#!/usr/bin/env bash
# Exercise only a newly created harmless container and one named receipt.
set -euo pipefail
umask 077
here=$(cd -- "$(dirname -- "$0")" && pwd)
source "$here/bounded_inert_start.sh"
[[ $# == 2 && $1 = /* ]]
out=$1 mode=$2
case $mode in normal|forced|missing|mismatch|symlink|nested|nested-forced) ;; *) exit 2;; esac
nested=no
if [[ $mode == nested* ]]; then
    nested=yes
    overlay=${INERT_PYTHON_OVERLAY:?absolute private inert Python overlay required}
    [[ $overlay = /* && -f $overlay/python3.12 && -d $overlay/usr/lib/python3.12 ]]
fi
mkdir -- "$out"
D=(env -i PATH=/usr/bin:/bin sudo -n env -i PATH=/usr/bin:/bin docker -H unix:///var/run/docker.sock)
image=sha256:73b999393d07f2bf65a40373778a44dc9a6d54ad7718d29247d8ff9413c4d6a8
id=$(timeout -k 2s 15s "${D[@]}" create --pull never --network none --ipc private \
    --user 65534:65534 --cap-drop ALL --security-opt no-new-privileges "$image" /bin/sh /tmp/inert-entry.sh)
[[ $id =~ ^[a-f0-9]{64}$ ]]
printf '%s\n' "$id" > "$out/id"
inspect() { timeout -k 2s 10s "${D[@]}" inspect --format "$1" "$id"; }
statefmt='{{.Id}}|{{.State.Status}}|{{.State.Pid}}|{{.State.ExitCode}}'
inspect "$statefmt" > "$out/created"
[[ $(<"$out/created") == "$id|created|0|0" ]]
profile=$(inspect '{{.Image}}|{{.HostConfig.NetworkMode}}|{{.HostConfig.IpcMode}}|{{len .Mounts}}|{{.Config.User}}|{{json .HostConfig.CapDrop}}|{{json .HostConfig.SecurityOpt}}|{{.Path}}|{{json .Args}}')
printf '%s\n' "$profile" > "$out/created.profile"
[[ $profile == "$image|none|private|0|65534:65534|[\"ALL\"]|[\"no-new-privileges\"]|/bin/sh|[\"/tmp/inert-entry.sh\"]" ]]
receipt_id=$id
[[ $mode != mismatch ]] || receipt_id=$(printf '%064d' 0)
{
    printf '%s\n' 'set -eu' '/bin/true'
    case $mode in
        missing) ;;
        symlink) printf '%s\n' 'ln -s harmless /tmp/receipt.json' ;;
        nested|nested-forced)
            printf 'exec /usr/bin/python3.12 -SB /tmp/channel-fixture/check_nested_channels.py probe %s %s\n' \
                "$id" "${mode#nested-}" ;;
        *) printf "echo '%s' > /tmp/receipt.json\n" \
               "{\"allocation\":\"$receipt_id\",\"child_wait\":0,\"kind\":\"INERT_FIXTURE\"}" ;;
    esac
    [[ $mode != forced ]] || printf '%s\n' 'echo inert-receipt-written' 'exec /bin/sleep 60'
} > "$out/inert-entry.sh"
chmod 644 "$out/inert-entry.sh"
timeout -k 2s 10s "${D[@]}" cp "$out/inert-entry.sh" "$id:/tmp/inert-entry.sh"
if [[ $nested == yes ]]; then
    mkdir -m 755 "$out/channel-fixture"
    cp "$here"/{check_nested_channels,effect_supervisor,effect_contract,effect_channels,effect_admission,effect_terminal}.py "$out/channel-fixture/"
    chmod 644 "$out/channel-fixture/"*.py
    timeout -k 2s 10s "${D[@]}" cp "$out/channel-fixture" "$id:/tmp/channel-fixture"
    timeout -k 2s 10s "${D[@]}" cp "$overlay/python3.12" "$id:/usr/bin/python3.12"
    timeout -k 2s 10s "${D[@]}" cp "$overlay/usr/lib/." "$id:/usr/lib/"
fi
budget=10s
[[ $mode != forced ]] || budget=2s
[[ $mode != nested-forced ]] || budget=5s
attach=0
bounded_inert_start "$id" "$budget" "$out/attach.stdout" "$out/attach.stderr" || attach=$?
state=$(inspect "$statefmt")
printf '%s\n' "$state" > "$out/stopped"
[[ $state == "$id|exited|0|"* ]] || { echo 'containment UNKNOWN; no export or replay' >&2; exit 1; }
accepted=no
if ((attach == 0)) && [[ $state == "$id|exited|0|0" ]]; then
    # Keep both daemon and validator failures. Never publish a partial receipt.
    if (timeout -k 2s 10s "${D[@]}" cp "$id:/tmp/receipt.json" - | head -c 16385 |
        python3 -ISB "$here/inert_stopped_receipt.py" "$id" "$nested") > "$out/receipt.pending" 2> "$out/export.stderr"; then
        mv -- "$out/receipt.pending" "$out/receipt.json"
        accepted=yes
    else
        rm -- "$out/receipt.pending"
    fi
fi
[[ $(inspect "$statefmt") == "$state" ]]
timeout -k 2s 10s "${D[@]}" rm "$id" > "$out/removed"
[[ $(<"$out/removed") == "$id" ]]
printf '%s: inert receipt accepted=%s; %s\n' "$mode" "$accepted" "$state"
case $mode in
    normal|nested) [[ $accepted == yes ]];;
    nested-forced) [[ $accepted == no && $attach == 124 && $state == "$id|exited|0|137" && ! -e $out/export.stderr ]] &&
        grep -Fxq 'nested-receipt-written' "$out/attach.stdout";;
    forced) [[ $accepted == no && $attach == 124 && $state == "$id|exited|0|137" && ! -e $out/export.stderr ]] &&
        grep -Fxq 'inert-receipt-written' "$out/attach.stdout";;
    missing) [[ $accepted == no && $attach == 0 ]] && grep -Fq 'Could not find the file' "$out/export.stderr";;
    mismatch) [[ $accepted == no && $attach == 0 ]] && grep -Fxq 'semantic receipt mismatch; no replay' "$out/export.stderr";;
    symlink) [[ $accepted == no && $attach == 0 ]] && grep -Fxq 'expected a bounded regular receipt.json' "$out/export.stderr";;
esac
