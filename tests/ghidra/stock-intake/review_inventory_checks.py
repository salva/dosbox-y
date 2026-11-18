"""Independent NONLIVE review checks; accepts a private writable offline plan only.
No supervisor, Application initialization, transport, or live descriptor publication.
Run: python3 -B review_inventory_checks.py /absolute/private/offline-plan.json
"""
import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch
import admission as a
import admission_verify as av

plan = Path(sys.argv[1])
d = a.load(plan)
base = plan.parent
assert plan.name == 'offline-plan.json' and os.access(plan, os.W_OK)
assert not (base/'descriptor.pending').exists()
assert not (base/'descriptor-v2.json').exists()
a.verify(d)
print('NONPUBLISHING_PRIVATE_PLAN', a.digest(plan.read_bytes()), a.digest(a.encode(d['manifest'])))

# All changes below are ours, restored exactly; never operate on inherited roots.
assert str(base).startswith(str(Path(os.environ['SAIVAGE_CARD_SHELL_ROOT']).resolve())+'/')
for label, target in [('code', Path(d['paths']['parser'])),
                      ('dependency', Path(d['paths']['python_package'])/'__init__.py'),
                      ('config', Path(d['paths']['config']))]:
    original = target.read_bytes()
    try:
        target.write_bytes(original+b'\n# independent negative\n')
        try: a.verify_inventory(d)
        except ValueError as error:
            delta=json.loads(str(error).split(': ',1)[1])
            assert list(delta['changed']) == [str(target)]
            print('REJECT_MUTATION', label, str(target))
        else: raise AssertionError(label)
    finally: target.write_bytes(original)

with tempfile.TemporaryDirectory(dir=base, prefix='review-negative-') as tmp:
    r=Path(tmp); immutable=r/'inputs'; immutable.mkdir()
    (immutable/'file').write_text('x')
    (immutable/'dir').mkdir(); (immutable/'dir'/'child').write_text('y')
    (immutable/'link').symlink_to('dir')
    before=a.inventory([str(immutable)])
    assert str(immutable/'link'/'child') not in before  # link identity, not target traversal
    (immutable/'link').unlink(); (immutable/'link').symlink_to('missing')
    (immutable/'file').chmod(0o700)
    (immutable/'added').write_text('z'); (immutable/'dir'/'child').unlink()
    delta=a.inventory_diff(before,a.inventory([str(immutable)]))
    assert list(delta['added']) == [str(immutable/'added')]
    assert list(delta['removed']) == [str(immutable/'dir'/'child')]
    assert list(delta['changed']) == [str(immutable/'file'),str(immutable/'link')]
    small=dict(paths=dict(gates=str(r/'gates'),project=str(r/'project'),java_home=str(r/'home')),
               environment=dict(HOME=str(r/'home'),XDG_RUNTIME_DIR=str(r/'run'),GHIDRA_MCP_FILE_ROOT=str(r/'project/files')),
               roots=[str(immutable)])
    for value in (str(immutable), str(immutable/'new'), str(r), str(r/'absent'/'..'/'home')):
        bad=copy.deepcopy(small);bad['environment']['HOME']=value
        try: a.verify_output_roots(bad)
        except ValueError: pass
        else: raise AssertionError(value)
    (r/'alias').symlink_to(immutable, target_is_directory=True)
    bad=copy.deepcopy(small);bad['environment']['HOME']=str(r/'alias'/'cache')
    try:a.verify_output_roots(bad)
    except ValueError:pass
    else:raise AssertionError('symlink output')
    print('DIFF_MODE_LINK_AND_OUTPUT_NEGATIVES_PASS')
    # Debugger supervisor derives output base from project.parent, validator from gates.parent.
    other=r/'other';other.mkdir();(other/'tmp').mkdir()
    mismatch=copy.deepcopy(small);mismatch['paths']['project']=str(other/'project')
    mismatch['environment']['GHIDRA_MCP_FILE_ROOT']=str(other/'project/files')
    mismatch['roots']=[str(other/'tmp')]
    try:a.verify_output_roots(mismatch)
    except ValueError as error:
        assert 'output base mismatch' in str(error)
    else:raise AssertionError('alternate output base accepted')
    print('F1_OUTPUT_BASE_MISMATCH_REJECTED')

# Run the real offline phase, injecting a private effect only AFTER the last subprocess.
real_run=subprocess.run
last=d['paths']['catalog_probe']
target=Path(d['paths']['config']); original=target.read_bytes()
def phase_mutation(*args, **kwargs):
    result=real_run(*args, **kwargs)
    if last in args[0]: target.write_bytes(original+b'\n# post phase effect\n')
    return result
try:
    with patch.object(av.subprocess,'run',side_effect=phase_mutation):
        try:av.verify(d,plan)
        except ValueError as error:
            assert 'complete candidate inventory changed' in str(error)
            assert str(target) in str(error)
            print('FINAL_PHASE_REJECTS_CONFIG_MUTATION')
        else:raise AssertionError('post-phase mutation missed')
finally:target.write_bytes(original)

# The external plan is not inventoried: preserve this distinction from immutable inputs.
original_plan=plan.read_bytes()
def plan_mutation(*args, **kwargs):
    result=real_run(*args, **kwargs)
    if last in args[0]:
        changed=copy.deepcopy(d);changed['manifest'][str(target)]['sha256']='0'*64
        plan.write_bytes(a.encode(changed))
    return result
try:
    with patch.object(av.subprocess,'run',side_effect=plan_mutation):
        try:av.verify(d,plan)
        except ValueError as error:
            assert 'descriptor changed during phase A' in str(error)
        else:raise AssertionError('external manifest change accepted')
    assert plan.read_bytes()!=original_plan
    print('F2_EXTERNAL_PLAN_SELF_CHANGE_REJECTED')
finally:plan.write_bytes(original_plan)
receipt=Path(d['paths']['gates'])/'REVIEW_PRIVATE.receipt'
try:
    receipt.write_text('first');a.verify_inventory(d)
    receipt.write_text('second');a.verify_inventory(d)
    print('EXTERNAL_RECEIPT_NOT_IMMUTABLE_EXPECTED')
finally:receipt.unlink()
a.verify(d)
print('RESTORED_PRIVATE_INVENTORY_PASS')
