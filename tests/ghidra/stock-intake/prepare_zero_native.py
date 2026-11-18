"""Derive a separate zero-native review input from a fresh review-v5 combined plan.

No publication/admission/GUI. Use a new guest-owned plan, never a live or old target.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit('required: ABSOLUTE_FRESH_COMBINED_ROOT [ABSOLUTE_GUEST_CLOSURE_ROOTS_JSON]')
    root = Path(sys.argv[1])
    if not root.is_absolute() or root.resolve(strict=True) != root:
        raise ValueError('expected a canonical fresh root')
    here = Path(__file__).resolve().parent
    sys.path.insert(0, str(root/'inputs'))
    import admission as a
    plan = root/'offline-plan.json'
    d = a.load(plan)
    a.verify(d)
    p = d['paths']
    if Path(p['gates']).parent != root or Path(p['parser']).parent != root/'inputs':
        raise ValueError('not the local combined input')
    if any((root/name).exists() for name in ('descriptor-v2.json', 'tmp', 'cache', 'settings')):
        raise ValueError('previous publication or runtime outputs; no reuse')
    if list(Path(p['gates']).iterdir()) or list(Path(p['project']).glob('*.gpr')):
        raise ValueError('not a pristine combined input')
    if json.loads((root/'inputs/routing.json').read_bytes()) != {'project': 'combined'}:
        raise ValueError('expected combined plan')
    if not os.path.samefile(sys.executable, p['python']):
        raise ValueError('expected admitted interpreter')
    # Separate inventoried root; never replace a reviewed input or its compiled classes.
    dest = root/'zero-native-inputs'
    dest.mkdir(mode=0o700)
    classes = dest/'classes'
    classes.mkdir()
    for name in ('CombinedInstalledWitness.java', 'runtime_replies.py', 'zero_native_supervisor.py', 'prepare_zero_native.py'):
        shutil.copyfile(here/name, dest/name)
    for name in ('qualifier_checks.py', 'qualifier_process.py'):
        shutil.copyfile(here.parent/'routing-replacement'/name, dest/name)
    for name in ('admission.py', 'admission_verify.py'):
        shutil.copyfile(root/'inputs'/name, dest/name)
    shutil.copytree(p['java_classes'], classes, dirs_exist_ok=True)
    # OwnedClosure and AdmissionCatalog remain from the verified exact baseline.
    cp = a.classpath([str(classes)]+d['classpath'])
    subprocess.run([str(Path(p['java']).with_name('javac')), '-cp', cp, '-d', str(classes), str(dest/'CombinedInstalledWitness.java')],
                   cwd=root, env=d['environment'], check=True)
    a.verify(d)
    p.update(java_classes=str(classes), supervisor=str(dest/'zero_native_supervisor.py'), harness=str(dest/'CombinedInstalledWitness.java'),
             parser=str(dest/'admission.py'), verifier=str(dest/'admission_verify.py'))
    d['roots'].append(str(dest))
    # On the host this remains a diagnostic plan. The actual guest plan binds
    # these paths and the independently reviewed rootfs closure manifest.
    if len(sys.argv) == 3:
        closure = Path(sys.argv[2])
        closure = a.absolute(str(closure))
        paths = json.loads(closure.read_bytes(), object_pairs_hook=a.unique)
        required = {'/usr/lib/python3.12', '/usr/bin/xauth', '/usr/bin/xkbcomp', '/usr/share/X11/xkb', '/proof/x-client'}
        if type(paths) is not list or not required <= set(paths):
            raise ValueError('missing guest Python/X closure roots')
        d['roots'] += [str(closure), *paths]
        d['manifest'].update(a.inventory([str(closure), *paths]))
    d['manifest'].update(a.inventory([str(dest)]))
    output = root/'zero-native-offline-plan.json'
    with output.open('xb') as f:
        f.write(a.encode(d))
    output.chmod(0o400)
    a.verify(a.load(output))
    print('NONPUBLISHING', output, a.digest(output.read_bytes()))


if __name__ == '__main__':
    main()
