#!/usr/bin/env bash
# Prepare only the candidate's two changed files. Never edit an installed tree.
set -euo pipefail
original_repo=${1:?original source repository}
inert_runtime=${2:?unchanged owner-local inert runtime copy}
out=${3:?fresh output directory (must not exist)}
root=$(cd -- "$(dirname -- "$0")" && pwd)
rev=f7a31e1f305942d718251bf693c6d08aa9e7fa31
source_path=contrib/ghidra/lua/host.lua
installed_path=share/dosbox-ghidra/lua/5.4/host.lua
mkdir -m 700 -- "$out"
out=$(cd -- "$out" && pwd)
cd -- "$out"
mkdir -p -- "source/$(dirname -- "$source_path")" "delta/runtime/$(dirname -- "$installed_path")" delta/session
git -C "$original_repo" show "$rev:$source_path" > "source/$source_path"
check() { printf '%s  %s\n' "$1" "$2" | sha256sum --check --strict; }
check 14480dc98b89474a9f120f1256ee969b9cbf42f681c0edfb0e1b1904ba7b159c "source/$source_path"
cmp -- "source/$source_path" "$inert_runtime/$installed_path"
(cd source; git apply --check "$root/owner-load-receipt.patch"; git apply "$root/owner-load-receipt.patch")
install -m 0644 "source/$source_path" "delta/runtime/$installed_path"
check 9a2eaeb9250f96748679556cd72fc0ce36bd51cdcab1a8fec6e856e3d4fe11b1 "delta/runtime/$installed_path"
check 49dccee80525cb4310ba4f0ec90bbfaa79c0d6161af150db1c0da2f4f1d4191c "$root/host.lua"
sed '/^return {$/a\    qualification_initial_com_receipt = true,' "$root/host.lua" > delta/session/host.lua
chmod 0644 delta/session/host.lua
(cd delta; sha256sum "runtime/$installed_path" session/host.lua) > delta.sha256
