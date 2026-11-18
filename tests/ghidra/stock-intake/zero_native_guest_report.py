"""Export only bounded terminal state and the review-plan identity."""
import hashlib
import json
from pathlib import Path

root = Path('/tmp/qualification')
gates = root/'receipts'
plan = root/'zero-native-offline-plan.json'
allow = ('JVM_EXITED', 'XVFB_EXITED', 'JVM_CONTAINMENT_UNKNOWN', 'XVFB_CONTAINMENT_UNKNOWN', 'X_AUTH')
receipts = {}
for name in allow:
    file = gates/(name+'.json')
    if file.is_file() and file.stat().st_size <= 1024:
        receipts[name] = json.loads(file.read_bytes())
print(json.dumps({'plan_sha256': hashlib.sha256(plan.read_bytes()).hexdigest() if plan.is_file() else None,
                  'receipt_sha256': {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                                     for p in sorted(gates.iterdir())[:128]
                                     if p.is_file() and p.suffix in ('.receipt', '.json') and p.stat().st_size <= 1048576}
                                    if gates.is_dir() else {},
                  'terminal_receipts': receipts,
                  'loopback_only': sorted(p.name for p in Path('/sys/class/net').iterdir()) == ['lo'],
                  'inet_empty': {n: len((Path('/proc/net')/n).read_text().splitlines()) == 1 for n in ('tcp','tcp6','udp','udp6')},
                  'x_socket_absent': not Path('/tmp/.X11-unix/X292').exists(),
                  'x_lock_absent': not Path('/tmp/.X292-lock').exists()}))
