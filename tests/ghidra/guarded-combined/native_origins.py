#!/usr/bin/env python3
"""Bind loader-resolved files in an inert merged root to exact reviewed origins."""
import json
import os
from pathlib import Path, PurePosixPath
import stat
import sys

from native_overlay import identity


def resolve(root, path):
    todo = list(PurePosixPath(path).parts[1:])
    parts = []
    links = {}
    while todo:
        part = todo.pop(0)
        if part == '..':
            if parts:
                parts.pop()
            continue
        current = root.joinpath(*parts, part)
        mode = current.lstat().st_mode
        if stat.S_ISLNK(mode):
            if len(links) >= 40 or current in links:
                raise ValueError(f'symlink cycle: {path}')
            dest = PurePosixPath(os.readlink(current))
            links[current] = identity(current)
            if dest.is_absolute():
                parts.clear()
            todo[:0] = dest.parts[1:] if dest.is_absolute() else dest.parts
        else:
            if todo and not stat.S_ISDIR(mode):
                raise ValueError(f'not a directory: {current}')
            parts.append(part)
    return root.joinpath(*parts), links


def inventory(root, base, overlay, runtime, paths):
    def origin(path, actual):
        rel = path.relative_to(root).as_posix()
        if rel in overlay:
            row = overlay[rel]
            if row['item'] != actual:
                raise ValueError(f'overlay mismatch: {rel}')
            return row['packages']
        if rel.startswith('opt/runtime/'):
            if actual[0] != 'file' or runtime.get(rel.removeprefix('opt/runtime/')) != actual[2]:
                raise ValueError(f'runtime mismatch: {rel}')
            return ['runtime.sha256']
        if identity(base / rel) != actual:
            raise ValueError(f'base mismatch: {rel}')
        return ['verified base layer']

    for path in sorted(set(paths)):
        if not path.startswith('/') or path.startswith('//'):
            raise ValueError(f'expected absolute loader path: {path}')
        resolved, links = resolve(root, path)
        actual = identity(resolved)
        if actual[0] != 'file':
            raise ValueError(f'expected regular file: {resolved}')
        yield path, {'resolved': resolved.relative_to(root).as_posix(),
                     'item': actual, 'origins': origin(resolved, actual),
                     'links': {p.relative_to(root).as_posix(): [v, origin(p, v)] for p, v in links.items()}}


if __name__ == '__main__':
    root, base, overlay, runtime, *inputs = map(Path, sys.argv[1:])
    ledger = {p.removeprefix('./'): digest for digest, p in
              (line.split(maxsplit=1) for line in runtime.read_text().splitlines())}
    paths = [line for inp in inputs for line in inp.read_text().splitlines()]
    rows = dict(inventory(root, base, json.loads(overlay.read_text()), ledger, paths))
    print(json.dumps(rows, sort_keys=True, separators=(',', ':')))
