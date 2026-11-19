#!/bin/bash
# Called only by the allocation owner, after its one bounded attach attempt.
# No start, kill, replay or removal here. D is the owner's daemon command array.
export_stopped_terminal_projection() (
    set -euo pipefail
    local id=$1 plan=$2 attach=$3 pending=$4 here=$5 state
    [[ $id =~ ^[a-f0-9]{64}$ && $plan =~ ^[a-f0-9]{64}$ && $attach == 0 ]] || exit 1
    state=$(timeout -k 2s 10s "${D[@]}" inspect --format '{{.Id}}|{{.State.Status}}|{{.State.Pid}}|{{.State.ExitCode}}' "$id")
    [[ $state == "$id|exited|0|0" ]] || exit 1
    timeout -k 2s 10s "${D[@]}" cp "$id:/tmp/guarded-combined/receipts/TERMINAL_PROJECTION.json" - |
        head -c 16385 | python3 -ISB "$here/stopped_terminal_projection.py" "$id" "$plan" > "$pending"
)
