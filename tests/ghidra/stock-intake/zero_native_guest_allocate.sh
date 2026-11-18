#!/usr/bin/env bash
# Allocate only a fresh private stopped overlay from verified immutable inputs.
set -euo pipefail
[[ $# == 6 ]] || { echo 'usage: bash zero_native_guest_allocate.sh NEW_DIR EXACT20 PIN PY_DEBS X_INPUT FONT_DEBS' >&2; exit 2; }
root=$1 b=$2 pin=$3 py=$4 x=$5 fonts=$6
src=$(cd "$(dirname "$0")/../../.."; pwd -P)
t=$src/tests/ghidra
name=tea-zero-$(cat /proc/sys/kernel/random/uuid)
image=ubuntu:24.04@sha256:73b999393d07f2bf65a40373778a44dc9a6d54ad7718d29247d8ff9413c4d6a8
d() { env -i PATH=/usr/bin:/bin sudo -n env -i PATH=/usr/bin:/bin docker -H unix:///var/run/docker.sock "$@"; }
check() { printf '%s  %s\n' "$1" "$2" | sha256sum -c; }
review=/work/dosbox-y/.saivage/work/cards/card-t-c-e-c/shell/review
package=${review%/*}/package
retained=/work/dosbox-y/.saivage/work/cards/card-t-c-b/shell/baseline
mkdir -m700 "$root"
fs=$root/rootfs
mkdir -p "$fs/proof/exact20" "$fs/proof/src/stock-intake" "$fs/proof/src/routing-replacement"
check ebc383f6e9d59f049e8791f699a047019f8b7599cd8d79ec016bad4dc28b9c10 "$pin"
cp "$pin" "$fs/proof/pin.json"
chmod 0444 "$fs/proof/pin.json"
check f735280f276c29a471fad2ffeb38f791249b89e05ba11efd1181ed2ff7c797fc "$py/verified.sha256"
check 1b4c0d26c5bce36551f4fb19b173d14e268aaa511f9f6b3571cbb9f42efbf305 "$x/verified.sha256"
extract() {
 (cd "$1"; sha256sum -c "$2")
 while read -r hash f; do dpkg-deb -x "$1/$f" "$fs"; done < "$2"
}
extract "$x/debs" "$x/verified.sha256"
extract "$py" "$py/verified.sha256"
extract "$fonts" "$t/stock-intake/zero_native_font_inputs.sha256"
# No distro startup hook is needed by the original installed entry. Strip this
# one known package hook from the staged overlay, not from the host or base image.
if [[ -L $fs/usr/lib/python3.12/sitecustomize.py ]]; then
 [[ $(readlink "$fs/usr/lib/python3.12/sitecustomize.py") == /etc/python3.12/sitecustomize.py ]]
 rm "$fs/usr/lib/python3.12/sitecustomize.py"
fi
[[ ! -e $fs/usr/lib/python3.12/sitecustomize.py ]]
cp "$t/routing-replacement/offline-inputs.sha256" "$fs/proof/exact20.sha256"
while read -r hash f; do cp "$b/$f" "$fs/proof/exact20/$f"; done < "$fs/proof/exact20.sha256"
(cd "$fs/proof/exact20"; sha256sum -c ../exact20.sha256)
cp "$t/stock-intake/"{CombinedInstalledWitness.java,prepare_zero_native.py,zero_native_supervisor.py,runtime_replies.py} "$fs/proof/src/stock-intake/"
cp "$t/routing-replacement/"{qualifier_checks.py,qualifier_process.py} "$fs/proof/src/routing-replacement/"
cp "$t/stock-intake/zero_native_guest_entry.sh" "$fs/proof/entry.sh"
cp "$t/stock-intake/zero_native_guest_binding.py" "$fs/proof/binding.py"
cp "$t/stock-intake/zero_native_guest_report.py" "$fs/proof/report.py"
cp "$t/stock-intake/ZeroNativeFontProbe.java" "$fs/proof/ZeroNativeFontProbe.java"
cc -O2 -Wall -Wextra -Werror '-DWITNESS_DISPLAY=":292"' -DWITNESS_WIDTH=1280 -DWITNESS_HEIGHT=900 "$t/routing-replacement/x_client.c" -lX11 -o "$fs/proof/x-client"
check 80eda059001d133e4f923569e50bf25a081802be56a080deb0cc7e42187ff85c "$review/package-review-descriptor-v1.json"
check 694c615e762149fa3516bb56c102f1a4d58a30e3d0d6f4a067a91443bf7d65bb "$retained/artifacts.sha256"
check 5a1a032dcdaaf85dff13117dfe7b498d35815d4340bda542dff2c1654e3f2c1a "$retained/python-resolved.txt"
copy_file() { mkdir -p "$fs$(dirname "$1")"; cp --preserve=mode "$1" "$fs$1"; }
copy_tree() { mkdir -p "$fs$(dirname "$1")"; cp -a "$1" "$fs$1"; }
copy_file "$review/package-review-descriptor-v1.json"
chmod 0444 "$fs$review/package-review-descriptor-v1.json"
while read -r f; do copy_file "$f"; chmod 0444 "$fs$f"; done < <(python3 -c 'import json,sys;print(*(m["path"] for m in json.load(open(sys.argv[1]))["manifests"].values()),sep="\n")' "$review/package-review-descriptor-v1.json")
for f in consumer runtime mcp-modules example; do copy_tree "$package/$f"; done
for f in artifacts.sha256 python-resolved.txt; do copy_file "$retained/$f"; done
sha256sum -c "$retained/artifacts.sha256"
while read -r hash f; do copy_file "$f"; done < "$retained/artifacts.sha256"
copy_tree "$retained/gui-deps"
while read -r f; do copy_tree "$f"; done < <(python3 -c 'import json,sys;from pathlib import Path as P;p=json.load(open(sys.argv[1]))["paths"];print(P(p["java"]).parent.parent);print(P(p["parser"]).parent)' "$pin")
# Only package directory placeholders may appear in legacy lib/bin trees.
for top in lib bin sbin; do
 [[ ! -e $fs/$top || -z $(find "$fs/$top" ! -type d -print) ]]
done
[[ -z $(find "$fs" \( \( ! -type f ! -type d ! -type l \) -o -perm /6000 \) -print -quit) ]]
for ns in net pid mnt ipc; do printf '%s %s\n' "$ns" "$(readlink "/proc/self/ns/$ns")"; done > "$fs/proof/outer.txt"
# Host owns the exact ingress bytes; no bind mount. No Docker credentials/env forwarded.
tar -C "$fs" --owner=0 --group=0 -cf "$root/ingress.tar" etc proof usr var work
sha256sum "$root/ingress.tar" > "$root/ingress.sha256"
read -r image_id platform digests < <(d image inspect --format '{{.Id}} {{.Os}}/{{.Architecture}} {{range .RepoDigests}}{{.}} {{end}}' "$image")
[[ $image_id =~ ^sha256:[a-f0-9]{64}$ && $platform == linux/amd64 && " $digests " == *" ubuntu@${image#*@} "* ]]
id=$(d create --name "$name" --pull never --network none --ipc private --init \
  --user 65534:65534 --cap-drop ALL --security-opt no-new-privileges \
  --tmpfs /tmp:rw,exec,nosuid,nodev,mode=1777 --tmpfs /run:rw,nosuid,nodev,mode=1777 \
  --entrypoint /usr/bin/sleep "$image" infinity)
[[ $id =~ ^[a-f0-9]{64}$ ]]
printf '%s\n' "$id" > "$root/id"
printf '%s\n' "$name" > "$root/name"
actual=$(d inspect --format '{{.Image}}|{{.Name}}|{{.HostConfig.NetworkMode}}|{{.HostConfig.PidMode}}|{{.HostConfig.IpcMode}}|{{.HostConfig.Privileged}}|{{json .HostConfig.Binds}}|{{len .HostConfig.PortBindings}}|{{len .Mounts}}|{{.HostConfig.Init}}|{{.HostConfig.PublishAllPorts}}|{{.HostConfig.CgroupnsMode}}|{{.Config.User}}|{{.HostConfig.ReadonlyRootfs}}|{{json .HostConfig.CapDrop}}|{{json .HostConfig.SecurityOpt}}' "$id")
printf '%s\n' "$actual" > "$root/inspect.txt"
[[ $actual == "$image_id|/$name|none||private|false|null|0|0|true|false|private|65534:65534|false|[\"ALL\"]|[\"no-new-privileges\"]" ]]
d cp - "$id:/" < "$root/ingress.tar"
d start "$id"
printf 'Fresh owned guest %s %s; no installed candidate effect. Use zero_native_guest_control.sh compose.\n' "$name" "$id"
