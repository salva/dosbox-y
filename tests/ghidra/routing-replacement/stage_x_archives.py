#!/usr/bin/env python3
"""Stage an exact, authenticated Ubuntu dependency plan outside the guest."""
import hashlib
import pathlib
import re
import shutil
import subprocess as sp
import sys


def records(text):
    for stanza in text.split('\n\n'):
        yield dict(line.split(': ', 1) for line in stanza.splitlines() if re.match(r'^\w[\w-]*: ', line))


def main(root):
    lists = pathlib.Path('/var/lib/apt/lists')
    plan = [m.groups() for line in (root/'simulation.txt').read_text().splitlines()
            if (m := re.fullmatch(r'Inst ([\w.+-]+) \((\S+) .* \[(amd64|all)\]\)', line))]
    if not plan or len(plan) != sum(s.startswith('Inst ') for s in (root/'simulation.txt').read_text().splitlines()):
        raise ValueError('incomplete solver plan')
    entries = {}
    for release in sorted(lists.glob('*_InRelease')):
        stem = release.name.removesuffix('_InRelease')
        host = stem.split('_')[0]
        if host not in ('archive.ubuntu.com', 'security.ubuntu.com'):
            continue
        sp.run(['gpgv', '--keyring', '/usr/share/keyrings/ubuntu-archive-keyring.gpg', str(release)], check=True)
        digest_rows = release.read_text().split('\nSHA256:\n', 1)[1].split('\nSHA512:', 1)[0]
        for name in ('main', 'universe'):
            indexes = [line.split() for line in digest_rows.splitlines() if line.endswith(f' {name}/binary-amd64/Packages')]
            if len(indexes) != 1:
                raise ValueError('missing signed package index')
            expected, size, _ = indexes[0]
            index = lists/f'{stem}_{name}_binary-amd64_Packages'
            b = index.read_bytes()
            if len(b) != int(size) or hashlib.sha256(b).hexdigest() != expected:
                raise ValueError(f'signed index mismatch: {index}')
            print(expected, index, flush=True)
            for p in records(b.decode()):
                key = tuple(p.get(k) for k in ('Package', 'Version', 'Architecture'))
                if key in plan:
                    value = (p['SHA256'], p['Filename'], int(p['Size']))
                    if key in entries and entries[key] != value:
                        raise ValueError(f'conflicting indexed identities: {key}')
                    entries[key] = value
    dest = root/'debs'
    dest.mkdir()
    missing = []
    rows = []
    for key in plan:
        digest, filename, size = entries[key]
        if not re.fullmatch(r'pool/[\w+./~-]+\.deb', filename) or '..' in pathlib.PurePosixPath(filename).parts:
            raise ValueError('invalid archive filename')
        local = dest/pathlib.Path(filename).name
        part = dest/'download.part'
        candidates = list(pathlib.Path('/var/cache/apt/archives').glob(f'{key[0]}_*.deb')) + [root/local.name]
        def valid(p):
            return p.is_file() and p.stat().st_size == size and hashlib.sha256(p.read_bytes()).hexdigest() == digest
        cached = next((p for p in candidates if valid(p)), None)
        if cached:
            shutil.copyfile(cached, part)
        else:
            for base in ('https://archive.ubuntu.com/ubuntu', 'https://security.ubuntu.com/ubuntu',
                         'https://snapshot.ubuntu.com/ubuntu/20261118T000000Z'):
                print(f'{base}/{filename}', flush=True)
                result = sp.run(['curl', '-fsS', '--connect-timeout', '5', '--max-time', '20',
                                 '--max-filesize', str(size), f'{base}/{filename}', '-o', str(part)])
                if result.returncode == 0 and valid(part):
                    break
                part.unlink(missing_ok=True)
        if not valid(part):
            missing.append(key)
            continue
        got = tuple(sp.check_output(['dpkg-deb', '-f', str(part), k], text=True).strip()
                    for k in ('Package', 'Version', 'Architecture'))
        if got != key:
            part.unlink()
            raise ValueError(f'archive control mismatch: {got} != {key}')
        part.rename(local)
        rows.append(f'{digest}  {local.name}\n')
    (root/'verified.sha256').write_text(''.join(rows))
    print('verified', len(rows), 'of', len(plan), 'missing', missing, flush=True)
    if missing:
        sys.exit(1)


if __name__ == '__main__':
    main(pathlib.Path(sys.argv[1]))
