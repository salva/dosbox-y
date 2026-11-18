#!/usr/bin/env bash
set -euo pipefail

# One predeclared inert allocation. No lookup or adoption on name conflict.
case ${1-} in
    candidate-volume) name=tea-volume-51f2; payload_bytes=1500000000; scratch=$name ;;
    '') name=tea-capability-lb-684e; payload_bytes=0; scratch=docker-capability-lb-684e ;;
    *) exit 2 ;;
esac
root="$SAIVAGE_CARD_SHELL_ROOT/$scratch"
image=ubuntu:24.04@sha256:73b999393d07f2bf65a40373778a44dc9a6d54ad7718d29247d8ff9413c4d6a8
d() { env -i PATH=/usr/bin:/bin /usr/bin/sudo -n /usr/bin/env -i PATH=/usr/bin:/bin /usr/bin/docker -H unix:///var/run/docker.sock "$@"; }
mkdir -m 700 "$root"
mkdir -m 777 "$root/capability"
cc -static -O2 -Wall -Wextra -Werror tests/ghidra/nested-docker-loopback.c -o "$root/capability/loopback"
sha256sum tests/ghidra/nested-docker-loopback.c "$root/capability/loopback"
read -r binary_hash _ < <(sha256sum "$root/capability/loopback")
tar -C "$root" -cf "$root/ingress.tar" capability
payload_hash=none
if ((payload_bytes)); then
    # Allocated non-sparse payload. Only its digest/length may cross back.
    dd if=/dev/urandom of="$root/capability/payload" bs=1000000 count="$((payload_bytes / 1000000))" status=none
    read -r payload_hash _ < <(sha256sum "$root/capability/payload")
    tar -C "$root" -rf "$root/ingress.tar" capability/payload
fi
stat -c 'archive %s bytes' "$root/ingress.tar"
sha256sum "$root/ingress.tar"
d image inspect --format '{{.Id}} {{.Os}}/{{.Architecture}} {{range .RepoDigests}}{{.}} {{end}}' "$image" | tee "$root/image.txt"
read -r image_id os digest_lines < "$root/image.txt"
[[ $image_id =~ ^sha256:[a-f0-9]{64}$ && $os == linux/amd64 && " $digest_lines " == *" ubuntu@${image#*@} "* ]]
for ns in net pid mnt ipc; do printf 'outer %s %s\n' "$ns" "$(readlink "/proc/self/ns/$ns")"; done | tee "$root/outer.txt"
id=$(d create --name tea-capability-lb-684e --pull never --network none --ipc private --init \
    --user 65534:65534 --cap-drop ALL --security-opt no-new-privileges \
    --tmpfs /tmp:rw,nosuid,nodev,mode=1777 --tmpfs /var/tmp:rw,nosuid,nodev,mode=1777 --tmpfs /run:rw,nosuid,nodev,mode=1777 \
    "$image" /bin/bash -euc '
    trap '\''printf "inert guest assertion failed at line %s\n" "$LINENO" >&2'\'' ERR
    [[ ! -v DISPLAY && ! -v SSH_AUTH_SOCK && ! -v DOCKER_HOST && ! -e /var/run/docker.sock ]]
    [[ $(ls /sys/class/net) == lo && $(wc -l </proc/net/route) == 1 ]]
    grep -Eq "^CapEff:[[:space:]]+0+$" /proc/self/status
    grep -Eq "^NoNewPrivs:[[:space:]]+1$" /proc/self/status
    [[ $(id -u):$(id -g) == 65534:65534 ]]
    for p in /tmp /var/tmp /run /dev/shm; do
        [[ $(stat -f -c %T "$p") == tmpfs && -w $p ]]
    done
    printf "%s  /capability/loopback\n" "$1" | sha256sum -c
    {
        if [[ $2 != 0 ]]; then
            [[ -f /capability/payload && ! -L /capability/payload && $(stat -c %s /capability/payload) == "$2" ]]
            printf "%s  /capability/payload\n" "$3" | sha256sum -c
            printf "payload %s bytes sha256 %s\n" "$2" "$3"
        fi
        for ns in net pid mnt ipc; do printf "guest %s %s\n" "$ns" "$(readlink "/proc/self/ns/$ns")"; done
        printf "only lo; empty IPv4 route table; private writable tmpfs; uid/gid 65534; CapEff0; NoNewPrivs1; no inherited channels\n"
        /capability/loopback
    } > /capability/receipt.txt
    cat /capability/receipt.txt
    ' -- "$binary_hash" "$payload_bytes" "$payload_hash")
[[ $id =~ ^[a-f0-9]{64}$ ]]
trap 'd rm -f "$id"' EXIT
printf 'owned %s\n' "$id"
# Delimit every value so empty default PID mode can be asserted too.
actual=$(d inspect --format '{{.Image}}|{{.HostConfig.NetworkMode}}|{{.HostConfig.PidMode}}|{{.HostConfig.IpcMode}}|{{.HostConfig.Privileged}}|{{json .HostConfig.Binds}}|{{len .HostConfig.PortBindings}}|{{len .Mounts}}|{{.HostConfig.Init}}|{{.HostConfig.PublishAllPorts}}|{{.HostConfig.UTSMode}}|{{.HostConfig.CgroupnsMode}}' "$id")
printf 'image|net|pid|ipc|privileged|binds|ports|mounts|init|publishAll|uts|cgroupns: %s\n' "$actual"
[[ $actual == "$image_id|none||private|false|null|0|0|true|false||private" ]]
d cp - "$id:/" < "$root/ingress.tar"
d start -a "$id" | tee "$root/attached.txt"
[[ $(d inspect --format '{{.State.Status}}:{{.State.ExitCode}}' "$id") == exited:0 ]]
# Sole egress file; stage and check before consuming content.
d cp "$id:/capability/receipt.txt" "$root/exported.txt"
[[ -f $root/exported.txt && ! -L $root/exported.txt && $(wc -c <"$root/exported.txt") -le 4096 ]]
tail -n +2 "$root/attached.txt" | cmp - "$root/exported.txt"
for ns in net pid mnt ipc; do
    outer=$(awk -v n="$ns" '$2==n {print $3}' "$root/outer.txt")
    inner=$(awk -v n="$ns" '$2==n {print $3}' "$root/exported.txt")
    [[ -n $outer && -n $inner && $outer != "$inner" ]]
done
sha256sum "$root/exported.txt"
d rm "$id"
trap - EXIT
printf 'guest exit0, exact bounded export and exact-ID removal verified\n'
