#!/usr/bin/env bash
# Operate only the exact allocation returned by zero_native_guest_allocate.sh.
set -euo pipefail
[[ $# -ge 2 ]] || exit 2
root=$1 mode=$2
id=$(cat "$root/id"); name=$(cat "$root/name")
[[ $id =~ ^[0-9a-f]{64}$ && $name == tea-zero-* ]]
d() { env -i PATH=/usr/bin:/bin sudo -n env -i PATH=/usr/bin:/bin docker -H unix:///var/run/docker.sock "$@"; }
[[ $(d inspect --format '{{.Id}} {{.Name}}' "$id") == "$id /$name" ]]
g() { d exec "$@"; }
entry() { g -i "$id" /usr/bin/env -i PATH=/usr/bin:/bin /bin/bash /proof/entry.sh "$@"; }
case $mode in
 compose)
  [[ $# == 2 ]]
  entry compose </dev/null
  # Export only the one generated review input, not application logs/rootfs.
  (set -o noclobber; g "$id" /usr/bin/head -c 8000001 /tmp/qualification/zero-native-offline-plan.json > "$root/plan.json")
  [[ $(wc -c < "$root/plan.json") -le 8000000 ]]
  sha256sum "$root/plan.json"
  (set -o noclobber; entry report </dev/null > "$root/pre-effect.json")
  [[ $(wc -c < "$root/pre-effect.json") -le 16384 ]]
  ;;
 run)
  [[ $# == 4 && $4 =~ ^[a-f0-9]{64}$ ]]
  [[ $(sha256sum "$3" | cut -d ' ' -f1) == "$4" ]]
  (set -o noclobber
   exec 3> "$root/run.exit"
   rc=0
   entry run "$4" < "$3" >/dev/null 2>&1 || rc=$?
   printf '%s\n' "$rc" >&3
   exit "$rc")
  ;;
 finish)
  [[ $# == 2 ]]
  (set -o noclobber; entry report </dev/null > "$root/terminal.json")
  [[ $(wc -c < "$root/terminal.json") -le 16384 ]]
  d stop -t 5 "$id"
  d inspect --format '{{.Id}} {{.State.Status}} {{.State.ExitCode}}' "$id" > "$root/container-exit.txt"
  d rm "$id"
  ;;
 *) exit 2;;
esac
