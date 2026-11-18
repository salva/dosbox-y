"""Installed-bridge qualifier segment; the owning JVM is launched separately.

Require a receipt reader backed by an independent producer. No CLI or
fallback producer can substitute SDK replies for server-side evidence.
"""
import json
from pathlib import Path

from qualifier_checks import exact_live_catalog
from qualifier_gate import Qualification
from qualifier_process import run_installed_bridge


async def qualify_bridge(admission, descriptor_path, identity, semantic, witness, *,
                         programs, tool_names, marker_program, marker_query,
                         marker_address, marker, errlog):
    descriptor_path = Path(descriptor_path)
    plan_bytes = descriptor_path.read_bytes()
    descriptor = admission.load(str(descriptor_path))
    admission.verify(descriptor)
    if descriptor_path.read_bytes() != plan_bytes:
        raise ValueError('descriptor changed before installed bridge spawn')
    paths = descriptor['paths']
    root = Path(paths['gates'])
    startup = root / 'PYTHON_LOADED.receipt'
    if startup.exists() or startup.is_symlink():
        raise ValueError('stale installed bridge startup receipt')
    gate = Qualification(root, identity, semantic)
    expected = descriptor['catalog']

    async def operation(session):
        await gate.run(session, catalog_check=lambda model: exact_live_catalog(
            model, Path(expected['path']), expected['sha256']), witness=witness,
            programs=programs, tool_names=tool_names, marker_program=marker_program,
            marker_query=marker_query, marker_address=marker_address, marker=marker)

    _, reap = await run_installed_bridge(descriptor, descriptor_path, operation, errlog)
    if descriptor_path.read_bytes() != plan_bytes:
        raise ValueError('descriptor changed during installed bridge segment')
    admission.verify(descriptor)
    admission.compare_python_receipt(descriptor, json.loads(startup.read_bytes(),
                                                           object_pairs_hook=admission.unique))
    with (root / 'qualifier-bridge-reap.json').open('x') as stream:
        json.dump(reap, stream, sort_keys=True)
    gate.permit_close(client_exit=reap['wait'], installed_identity_verified=True)
