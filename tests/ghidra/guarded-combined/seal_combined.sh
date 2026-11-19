#!/usr/bin/env bash
set -euo pipefail
umask 077
r=/tmp/guarded-combined
p=/proof/combined-install
[[ $(pwd) == / && ! -e $r/ingress.json && ! -L $r/ingress.json ]]
read -r id < "$p/guest-id"
[[ $id =~ ^[a-f0-9]{64}$ ]]
/usr/bin/python3.12 -B "$r/inputs/check_relocated_origins.py" / "$p/java-origins.json" "$p/origins.json"
/bin/bash "$p/install.sh" combined
"$r/installed/bin/python" -IB "$r/inputs/admission.py" --seal "$id"
if "$r/installed/bin/python" -IB "$r/inputs/admission.py" --descriptor "$r/ingress.json"; then
    exit 1
fi
if "$r/installed/bin/python" -IB "$r/inputs/admission.py" --seal "$id"; then
    exit 1
fi
