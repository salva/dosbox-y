#!/usr/bin/env bash
set -euo pipefail
trap 'printf "guest preflight assertion failed at line %s\n" "$LINENO" >&2' ERR
[[ ! -v DISPLAY && ! -v SSH_AUTH_SOCK && ! -v DOCKER_HOST && ! -e /var/run/docker.sock ]]
[[ $(id -u):$(id -g) == 65534:65534 && $(ls /sys/class/net) == lo ]]
[[ $(wc -l </proc/net/route) == 1 ]]
grep -Eq '^CapEff:[[:space:]]+0+$' /proc/self/status
grep -Eq '^NoNewPrivs:[[:space:]]+1$' /proc/self/status
for p in /tmp /var/tmp /run /dev/shm; do
    [[ $(stat -f -c %T "$p") == tmpfs && -w $p ]]
done
sha256sum -c /proof/client.sha256
export HOME=/proof XAUTHORITY=/proof/Xauthority
umask 077
[[ ! -e $XAUTHORITY && ! -e /tmp/.X11-unix/X1 && ! -e /tmp/.X1-lock ]]
touch "$XAUTHORITY" /proof/no-cookie
# Cookie travels on stdin only, never in guest receipts or shell traces.
printf 'add :1 MIT-MAGIC-COOKIE-1 %s\n' "$(od -An -N16 -tx1 -v /dev/urandom | tr -d ' \n')" | xauth -q
Xvfb :1 -screen 0 640x480x24 -auth "$XAUTHORITY" -nolisten tcp -noreset &
xpid=$!
trap 'kill -TERM "$xpid" 2>/dev/null || :; wait "$xpid" || :' EXIT
for ((i=0; i<100; i++)); do
    kill -0 "$xpid"
    [[ ! -S /tmp/.X11-unix/X1 ]] || break
    sleep 0.05
done
[[ -S /tmp/.X11-unix/X1 && $(stat -c %u /tmp/.X11-unix/X1) == 65534 ]]
[[ $(cat /tmp/.X1-lock) -eq $xpid ]]
grep -Eq '[[:space:]]@?/tmp/\.X11-unix/X1$' /proc/net/unix
# A TCP address at X11 display :1 would have local port 6001 (0x1771).
awk '$2 ~ /:1771$/ {found=1} END {exit found}' /proc/net/tcp /proc/net/tcp6
/usr/bin/timeout 5s /proof/x-client allow
XAUTHORITY=/proof/no-cookie /usr/bin/timeout 5s /proof/x-client deny
kill -TERM "$xpid"
wait "$xpid"
trap - EXIT
[[ ! -e /proc/$xpid && ! -e /tmp/.X1-lock && ! -e /tmp/.X11-unix/X1 ]]
if grep -Eq '[[:space:]]@?/tmp/\.X11-unix/X1$' /proc/net/unix; then exit 1; fi
rm "$XAUTHORITY" /proof/no-cookie
umask 022
{
    for ns in net pid mnt ipc; do printf 'guest %s %s\n' "$ns" "$(readlink "/proc/self/ns/$ns")"; done
    printf 'lo only; uid/gid65534; CapEff0; NoNewPrivs1; :1 Unix-only; 640x480x24 round trip; empty authority refused\n'
    printf 'owned Xvfb pid=%s wait=0; PID, lock, pathname and abstract sockets absent\n' "$xpid"
} > /proof/receipt.txt
cat /proof/receipt.txt
