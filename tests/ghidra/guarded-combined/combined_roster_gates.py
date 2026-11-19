"""One-shot roster gates for the already-owned installed SDK session.

The caller owns admission, lifecycle, deadlines and static assertions. The
DURING permit must not be published until those assertions and readbacks pass.
"""
import json
import os
import re
import stat
from pathlib import Path

from trace_replies import _unique, require_traces


class CombinedRosterGates:
    phases = ('PRE_MARKER', 'BEFORE', 'DURING', 'AFTER', 'POST_MARKER')

    def __init__(self, gates, nonce, release_before):
        if not callable(release_before):
            raise ValueError('protected BEFORE release required')
        if not re.fullmatch(r'[0-9a-f]{32}', nonce):
            raise ValueError('wrong qualification nonce')
        self.gates = Path(gates)
        self.nonce = nonce
        self.index = 0
        self.used = False
        self.release_before = release_before

    async def qualify(self, phase, client, validate_phase):
        if self.index == len(self.phases) or self.phases[self.index] != phase or self.used:
            raise ValueError('out-of-order or uncertain phase; no replay')
        self.used = True
        fd = os.open(self.gates / (phase + '.ready'), os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with os.fdopen(fd, 'rb') as f:
            if not stat.S_ISREG(os.fstat(f.fileno()).st_mode):
                raise ValueError('not a regular phase receipt')
            raw = f.read(2049)
        prefix = self.nonce.encode('ascii') + b'\n'
        if len(raw) > 2048 or not raw.startswith(prefix):
            raise ValueError('invalid phase receipt')
        facts = raw[len(prefix):]
        expected = {}
        if phase in ('BEFORE', 'DURING', 'AFTER'):
            expected['marker'] = 'owned-' + self.nonce
        if phase == 'DURING':
            native = json.loads(facts, object_pairs_hook=_unique)
            if (not isinstance(native, dict) or set(native) != {'native', 'modules', 'threads'}
                    or not isinstance(native['native'], str)):
                raise ValueError('invalid retained owner facts')
            expected.update(native)
        elif facts:
            raise ValueError('unexpected phase facts')
        result = await client.call_tool('debugger_traces', {})
        require_traces(result, **expected)
        await validate_phase(phase, result)
        if os.path.lexists(self.gates / 'scenario.abort'):
            raise ValueError('scenario aborted before permit; no replay')
        if phase == 'BEFORE':
            self.release_before(self.nonce)
        else:
            pending = self.gates / (phase + '.permit')
            with pending.open('xb') as f:
                f.write(f'{self.nonce} {phase}\n'.encode('ascii'))
            os.link(pending, self.gates / (phase + '.go'), follow_symlinks=False)
        self.index += 1
        self.used = False
