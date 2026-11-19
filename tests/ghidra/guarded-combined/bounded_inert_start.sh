#!/bin/bash
# Host-side one-attempt guard for a freshly created *inert* guest. No effect entry.
# Source from allocator after it validates the exact ID/image/entry/profile.
# Never interpret a forced stop as NORMAL or retry an uncertain start.
bounded_inert_start() {
    local id=$1 seconds=$2 expected state rc=0
    expected="$id|exited|0|0"
    # Include redirection failure in the containment branch. No diagnostic write
    # may precede the exact-ID kill attempt after a failed/unconfirmed attach.
    timeout -k 5s "$seconds" "${D[@]}" start -a "$id" > "$3" 2> "$4" || rc=$?
    if ((rc == 0)); then
        state=$(timeout -k 2s 10s "${D[@]}" inspect --format '{{.Id}}|{{.State.Status}}|{{.State.Pid}}|{{.State.ExitCode}}' "$id") || rc=$?
        [[ $state == "$expected" ]] || rc=1
    fi
    if ((rc != 0)); then
        timeout -k 2s 15s "${D[@]}" kill "$id" || :
        if state=$(timeout -k 2s 10s "${D[@]}" inspect --format '{{.Id}}|{{.State.Status}}|{{.State.Pid}}|{{.State.ExitCode}}' "$id") &&
            [[ $state == "$id|exited|0|"* ]]; then
            printf 'NOT NORMAL; exact allocation stopped: %s; no replay\n' "$state" >&2
        else
            printf 'NOT NORMAL; exact allocation %s containment UNKNOWN; no replay\n' "$id" >&2
        fi
        return "$rc"
    fi
}
