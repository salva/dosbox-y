"""Compose tar members from the exact retained inert inputs, never an old guest."""
import hashlib
import json
from pathlib import Path
import shutil
import sys

from admission import EMPTY, inventory
from native_overlay import identity


def pinned(path, digest):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f'wrong retained input digest: {path}')
    return data


def main(s, dst):
    here = Path(__file__).resolve().parent
    ref = s/'combined-inert.bbNblf'
    native = s/'native-closure.LZv1OS'
    awt = s/'combined-java-closure.zlRDRt'
    root = ref/'root'
    rel = Path('tmp/guarded-combined')
    retained = json.loads(pinned(ref/'combined-offline-v2-inventory.json',
        'e3afe59966f9de9b3876f7cb76cf5cea4e63c735a89a8aa62e740495406f2893'))
    copy = lambda a,b: shutil.copytree(a,b,symlinks=True)
    copy(root/'opt',dst/'opt')
    copy(root/rel,dst/rel)
    for name in set(EMPTY) - {'tmp'}:
        path = dst/rel/name
        if path.is_symlink() or path.stat().st_mode != 0o40700 or any(path.iterdir()):
            raise ValueError(f'not a pristine empty directory: {path}')
    actual = {str(Path(p).relative_to(dst)): row for p,row in
              inventory([dst/'opt', *(p for p in (dst/rel).iterdir() if p.name not in EMPTY)]).items()}
    if actual != retained:
        raise ValueError(f'retained inert inventory mismatch: {sorted(k for k in actual.keys() | retained.keys() if actual.get(k)!=retained.get(k))[:12]}')
    w = dst/'proof/combined-install'
    w.mkdir(parents=True)
    old = s/'combined-install-expat.6al8ci/fs/proof/combined-install/wheels.sha256'
    (w/'wheels.sha256').write_bytes(pinned(old,'530704a04acf502af048c3eb1b521b79aef40b4803295bc9a6ec60e40d7bb9fc'))
    copy(dst/rel/'wheelhouse', w/'wheels')
    for src, dest in [('inert_cp312_install.sh','install.sh'),('seal_combined.sh','seal.sh')]:
        shutil.copyfile(here/src,w/dest)
    shutil.copyfile(here/'admission.py',dst/rel/'inputs/admission.py')
    overlay = json.loads(pinned(native/'overlay-all.json',
        'cfff232d55d930ff099183a15ebf8c681b932fd599c5d92cd77f9005f5a92073'))
    overlay.pop('usr/lib/python3.12/sitecustomize.py')
    overlay.pop('etc/python3.12/sitecustomize.py')
    xtst = 'usr/lib/x86_64-linux-gnu/libXtst.so.6'
    ledgers = []
    for path, file, digest in [
        (native, 'origins.json', '5ec5434e7d601f567c4ad6398ad5b5b1a60d65f765e4de68375deba89bce4a77'),
        (awt, 'java-origins.json', '5ebd31b5b1a686a6d395cd88e8ef8f3a820508d4e9f810d9d213c3affaebf226')]:
        data = pinned(path/file,digest)
        (w/file).write_bytes(data)
        ledgers.append(json.loads(data))
    sources = {k: (native/'overlay-all'/k, v['item']) for k,v in overlay.items()}
    for k in (xtst, xtst+'.1.0'):
        if k in sources:
            raise ValueError('unexpected duplicate libXtst entry')
        row = next(v for v in ledgers[1].values() if v['resolved']==xtst+'.1.0')
        item = row['item'] if k.endswith('.1.0') else row['links'][xtst][0]
        sources[k] = (awt/'libxtst6'/k, item)
    for k, (src, expected) in sorted(sources.items()):
        if identity(src) != expected:
            raise ValueError(f'overlay substitution {k}')
        target = dst/k
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src,target,follow_symlinks=False)
    (w/'overlay-paths.json').write_text(json.dumps(sorted('/'+k for k in sources)))
    print(f'checked {len(actual)} retained input rows and copied {len(sources)} verified overlay leaves')


if __name__ == '__main__':
    s, dst = map(Path, sys.argv[1:])
    dst.mkdir(mode=0o700)
    main(s,dst)
