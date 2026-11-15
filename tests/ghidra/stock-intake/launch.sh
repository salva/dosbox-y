#!/bin/bash
set -euo pipefail
: "${INTAKE:?set evidence/build root}" "${JDK:?set JDK25 root}"
E=$(cat "$INTAKE/external-root.txt")
export GHIDRA_MCP_FILE_ROOT="$E/files" GHIDRA_MCP_ALLOW_SCRIPTS=0 XDG_RUNTIME_DIR="$E/run"
CP=$(find "$E/consumer/Ghidra" -name '*.jar' -printf '%p:')
exec "$JDK/bin/java" -Xmx2g -Duser.home="$E/home" -Dghidra.home="$E/consumer" -Dapplication.name=GhidraMCP -cp "$CP" com.xebyte.headless.GhidraMCPHeadlessServer --bind 127.0.0.1 --port 18979 --project "$E/files/intake.gpr"
