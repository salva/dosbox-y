#!/usr/bin/env bash
set -euo pipefail
# Exactly one fresh inert guest. A conflict is a refusal, not permission to adopt.
name=tea-x-preflight-231c
root="$SAIVAGE_CARD_SHELL_ROOT/$name"
inputs="$SAIVAGE_CARD_SHELL_ROOT/official-x-input-7d81"
src=tests/ghidra/routing-replacement
image=ubuntu:24.04@sha256:73b999393d07f2bf65a40373778a44dc9a6d54ad7718d29247d8ff9413c4d6a8
d() { env -i PATH=/usr/bin:/bin /usr/bin/sudo -n /usr/bin/env -i PATH=/usr/bin:/bin /usr/bin/docker -H unix:///var/run/docker.sock "$@"; }
mkdir -m 700 "$root"
printf '%s  %s\n' 1b4c0d26c5bce36551f4fb19b173d14e268aaa511f9f6b3571cbb9f42efbf305 "$inputs/verified.sha256" | sha256sum -c
(cd "$inputs/debs"; sha256sum -c ../verified.sha256)
# Extract only authenticated package payloads, not maintainer scripts. Install into
# the fresh stopped guest overlay, never the outer environment or base image.
mkdir "$root/rootfs"
while read -r hash filename; do
    dpkg-deb -x "$inputs/debs/$filename" "$root/rootfs"
done < "$inputs/verified.sha256"
# Package payload checks: no device nodes, FIFOs or privileged mode bits.
[[ -z $(find "$root/rootfs" \( \( ! -type f ! -type d ! -type l \) -o -perm /6000 \) -print) ]]
mkdir -m 0777 "$root/rootfs/proof"
cc -O2 -Wall -Wextra -Werror "$src/x_client.c" -lX11 -o "$root/rootfs/proof/x-client"
cp "$src/x_guest.sh" "$root/rootfs/proof/guest.sh"
read -r hash _ < <(sha256sum "$root/rootfs/proof/x-client")
printf '%s  /proof/x-client\n' "$hash" > "$root/rootfs/proof/client.sha256"
# All file payloads use usrmerge paths; the legacy /lib directory entries
# are empty and must not replace the pinned image's /lib symlink.
if [[ -d $root/rootfs/lib ]]; then
    [[ -z $(find "$root/rootfs/lib" ! -type d -print) ]]
fi
tar -C "$root/rootfs" --owner=0 --group=0 -cf "$root/ingress.tar" etc proof usr var
sha256sum "$src/x_client.c" "$src/x_guest.sh" "$root/ingress.tar"
for ns in net pid mnt ipc; do printf 'outer %s %s\n' "$ns" "$(readlink "/proc/self/ns/$ns")"; done > "$root/outer.txt"
read -r image_id os digest_lines < <(d image inspect --format '{{.Id}} {{.Os}}/{{.Architecture}} {{range .RepoDigests}}{{.}} {{end}}' "$image")
[[ $image_id =~ ^sha256:[a-f0-9]{64}$ && $os == linux/amd64 && " $digest_lines " == *" ubuntu@${image#*@} "* ]]
id=$(d create --name "$name" --pull never --network none --ipc private --init \
    --user 65534:65534 --cap-drop ALL --security-opt no-new-privileges \
    --tmpfs /tmp:rw,nosuid,nodev,mode=1777 --tmpfs /var/tmp:rw,nosuid,nodev,mode=1777 --tmpfs /run:rw,nosuid,nodev,mode=1777 \
    "$image" /bin/bash /proof/guest.sh)
[[ $id =~ ^[a-f0-9]{64}$ ]]
printf 'owned %s %s\n' "$name" "$id"
trap 'd rm -f "$id"' EXIT
actual=$(d inspect --format '{{.Image}}|{{.HostConfig.NetworkMode}}|{{.HostConfig.PidMode}}|{{.HostConfig.IpcMode}}|{{.HostConfig.Privileged}}|{{json .HostConfig.Binds}}|{{len .HostConfig.PortBindings}}|{{len .Mounts}}|{{.HostConfig.Init}}|{{.HostConfig.PublishAllPorts}}|{{.HostConfig.UTSMode}}|{{.HostConfig.CgroupnsMode}}' "$id")
printf '%s\n' "$actual"
[[ $actual == "$image_id|none||private|false|null|0|0|true|false||private" ]]
d cp - "$id:/" < "$root/ingress.tar"
d start -a "$id" | tee "$root/attached.txt"
[[ $(d inspect --format '{{.State.Status}}:{{.State.ExitCode}}' "$id") == exited:0 ]]
d cp "$id:/proof/receipt.txt" "$root/exported.txt"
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
