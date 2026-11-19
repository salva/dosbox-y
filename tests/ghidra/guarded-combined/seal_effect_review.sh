#!/bin/bash
# Seal-only entry for author review. No effect supervisor dispatch.
set -euo pipefail
umask 022
r=/tmp/guarded-combined
p=/proof/combined-install
c=/proof/combined-effect
cd "$r"
[[ $(id -u) == 0 && ! -e $c/authorize.json ]] || { echo 'seal bootstrap identity refused' >&2; exit 1; }
# A privileged staging shell does not enter the candidate. The install has
# its own cap/NNP checks and runs only after dropping all capability sets.
as_guest=(/usr/bin/setpriv --reuid=65534 --regid=65534 --clear-groups --inh-caps=-all --ambient-caps=-all --no-new-privs)
printf 'seal stage: final-path install\n' >&2
# Docker copy of the root-owned patch can replace implicit parent ownership.
chown 65534:65534 "$r"
for name in home java-home native-home native-run native-tmp project receipts run; do
    chown 65534:65534 "$r/$name"; chmod 700 "$r/$name"
done
chmod a+rx /proof "$p" "$p/wheels"
chmod a+r "$p/install.sh" "$p/wheels.sha256" "$p/wheels/"*.whl
# Install exactly once at final path before transferring ownership to root.
"${as_guest[@]}" /bin/bash "$p/install.sh" combined >&2
/usr/bin/python3.12 -B "$r/inputs/check_relocated_origins.py" / "$p/java-origins.json" "$p/origins.json" >&2
# Archive overlay parents came from the unprivileged seal. Normalize only
# the declared overlay leaves and their exact parents, without following links.
/usr/bin/python3.12 -ISB - "$p/overlay-paths.json" <<'PY'
import json, os, pathlib, stat, sys
names = set()
for name in json.load(open(sys.argv[1])):
    path = pathlib.Path(name)
    assert path.is_absolute() and '..' not in path.parts and path.parts[1] in ('usr','etc','var')
    names.update([path, *path.parents])
for path in sorted(names, key=lambda x: (len(x.parts), str(x))):
    os.chown(path, 0, 0, follow_symlinks=False)
    s = path.lstat()
    if not stat.S_ISLNK(s.st_mode):
        path.chmod(stat.S_IMODE(s.st_mode) & ~0o022)
PY
for dir in cache settings files; do install -d -o 65534 -g 65534 -m 700 "$r/$dir"; done
# ensurepip can leave install-time bytecode with non-reproducible paths.
# Remove only generated venv caches, then bind final regular-file hashes.
find "$r/installed" -type d -name __pycache__ -prune -exec rm -r -- {} +
find "$r/installed" -type d -exec chmod a+rx {} +
find "$r/installed" -type f -exec chmod a+r {} +
chmod a+x "$r/installed/bin/"*
find "$r/installed" -type f -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > "$r/installed.sha256"
chmod 444 "$r/installed.sha256"
for name in artifacts consumer drive inputs installed mcp-modules runtime session wheelhouse installed.sha256; do
    chown -hR 0:0 "$r/$name"
    chmod -R go-w "$r/$name"
    find "$r/$name" -type d -exec chmod a+rx {} +
    find "$r/$name" -type f -exec chmod a+r {} +
done
chown 0:0 "$r"; chmod 755 "$r"
chown -hR 0:0 /opt/jdk-25.0.5+8
chmod -R go-w /opt/jdk-25.0.5+8
"${as_guest[@]}" /usr/bin/env -i LANG=C.UTF-8 "$r/installed/bin/python" -IB "$r/inputs/effect_admission.py" --seal
