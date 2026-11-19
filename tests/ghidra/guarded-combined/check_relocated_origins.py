"""Read-only recheck of a relocated inert combined tree; never admits effects."""
import hashlib
import json
from pathlib import Path
import sys

from native_origins import identity, resolve


def rows(path):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f'duplicate key {key}')
            result[key] = value
        return result

    return json.loads(path.read_bytes(), object_pairs_hook=unique)


def check(root, ledgers):
    prior, current = '/opt/runtime/', '/tmp/guarded-combined/runtime/'
    for ledger in ledgers:
        table = rows(ledger)
        for name, row in table.items():
            if not name.startswith('/') or name.startswith('//'):
                raise ValueError(f'nonabsolute origin path: {name}')
            moved = name.startswith(prior)
            requested = current + name.removeprefix(prior) if moved else name
            target, links = resolve(root, requested)
            expected = row['resolved']
            if moved:
                if not expected.startswith(prior[1:]) or row['links']:
                    raise ValueError(f'unsupported relocated runtime link: {name}')
                expected = current[1:] + expected.removeprefix(prior[1:])
            if (target.relative_to(root).as_posix() != expected or list(identity(target)) != row['item'] or
                    {p.relative_to(root).as_posix(): list(v) for p, v in links.items()} !=
                    {p: v[0] for p, v in row['links'].items()}):
                raise ValueError(f'relocated origin mismatch: {name}')
        print(f'{ledger.name}: {len(table)} origin rows matched')
    custom = root / 'usr/lib/python3.12/sitecustomize.py'
    if custom.exists() or custom.is_symlink():
        raise ValueError('unexpected distro sitecustomize')


def main(args):
    if len(args) != 3:
        raise ValueError('expected ROOT JAVA-ORIGINS NATIVE-ORIGINS')
    root, *ledgers = [Path(p).resolve(strict=True) for p in args]
    for ledger in ledgers:
        print(ledger.name, hashlib.sha256(ledger.read_bytes()).hexdigest())
    check(root, ledgers)


if __name__ == '__main__':
    main(sys.argv[1:])
