#!/usr/bin/env python3
"""Merge separately extracted verified packages without running package hooks."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import sys


def identity(path):
    mode = path.lstat().st_mode
    if stat.S_ISLNK(mode):
        return ['link', os.readlink(path)]
    if stat.S_ISREG(mode) and not mode & 0o6000:
        with path.open('rb') as f:
            return ['file', mode & 0o777, hashlib.file_digest(f, 'sha256').hexdigest()]
    raise ValueError(f'unsupported entry: {path}')


def merge(base, packages, output, replacements):
    entries = {}
    directories = set()
    for package in sorted(packages):
        for current, dirs, files in os.walk(package, followlinks=False):
            for name in sorted(dirs + files):
                source = Path(current, name)
                rel = source.relative_to(package)
                top = rel.parts[0]
                if top in ('lib', 'lib64', 'bin', 'sbin'):
                    if not (base / top).is_symlink() or os.readlink(base / top) != f'usr/{top}':
                        raise ValueError(f'wrong usrmerge link: {top}')
                    rel = Path('usr') / rel
                key = rel.as_posix()
                if not source.is_symlink() and source.is_dir():
                    directories.add(key)
                    continue
                item = identity(source)
                if key in entries:
                    old, origins, _ = entries[key]
                    if old != item:
                        raise ValueError(f'package collision: {key}: {origins} / {package.name}')
                    origins.append(package.name)
                else:
                    entries[key] = (item, [package.name], source)
    inventory = {}
    used = set()
    for key in sorted(entries.keys() | directories):
        path = base / key
        for parent in Path(key).parents:
            if parent.as_posix() in entries or (base / parent).is_symlink():
                raise ValueError(f'symlink or file ancestor: {key} via {parent}')
        if key in directories:
            if key in entries or path.is_symlink() or (path.exists() and not path.is_dir()):
                raise ValueError(f'directory collision: {key}')
            continue
        item, origins, _ = entries[key]
        before = identity(path) if path.is_symlink() or path.exists() else None
        if before is not None and before != item:
            if replacements.get(key) != [before, item]:
                raise ValueError(f'unreviewed base replacement: {key}: {before} -> {item} ({origins})')
            used.add(key)
        inventory[key] = {'base': before, 'item': item, 'packages': origins}
    if used != replacements.keys():
        raise ValueError('unused reviewed replacement')
    output.mkdir(mode=0o700)
    for key in sorted(directories):
        (output / key).mkdir(parents=True, exist_ok=True)
    for key, (item, _, source) in sorted(entries.items()):
        target = output / key
        target.parent.mkdir(parents=True, exist_ok=True)
        if item[0] == 'link':
            target.symlink_to(item[1])
        else:
            shutil.copyfile(source, target)
            target.chmod(item[1])
    return inventory


if __name__ == '__main__':
    base, packages, output, replacements = map(Path, sys.argv[1:])
    rows = merge(base, packages.iterdir(), output, json.loads(replacements.read_text()))
    print(json.dumps(rows, sort_keys=True, separators=(',', ':')))
