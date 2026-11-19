import json
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest

from combined_roster_gates import CombinedRosterGates


class Client:
    def __init__(self, rows):
        self.rows = rows
        self.calls = []

    async def call_tool(self, name, args):
        self.calls.append((name, args))
        return SimpleNamespace(isError=False, content=[SimpleNamespace(type='text', text=json.dumps(self.rows))])


class TestGates(unittest.IsolatedAsyncioTestCase):
    async def test_order_and_validation_before_publication(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            nonce = 'a' * 32
            released = []
            gates = CombinedRosterGates(root, nonce, released.append)
            marker = dict(name='owned-' + nonce, current=False, module_count=0, thread_count=0)
            native = dict(name='owned-session', current=True, module_count=1, thread_count=1)
            phases = [[], [marker], [marker, native], [marker], []]
            async def verify(phase, _):
                if phase in ('PRE_MARKER', 'BEFORE'):
                    self.assertEqual(released, [])
                self.assertFalse((root / (phase + '.go')).exists())
            for phase, roster in zip(gates.phases, phases, strict=True):
                facts = json.dumps(dict(native=native['name'], modules=1, threads=1)) if phase == 'DURING' else ''
                (root / (phase + '.ready')).write_text(nonce + '\n' + facts)
                client = Client(roster)
                await gates.qualify(phase, client, verify)
                self.assertEqual(client.calls, [('debugger_traces', {})])
                if phase == 'BEFORE':
                    self.assertEqual(released, [nonce])
                    self.assertFalse((root / 'BEFORE.go').exists())
                    self.assertFalse((root / 'BEFORE.permit').exists())
                else:
                    self.assertEqual((root / (phase + '.go')).read_text(), f'{nonce} {phase}\n')
            with self.assertRaises(ValueError):
                await gates.qualify('POST_MARKER', client, verify)

    async def test_before_send_failure_has_no_file_fallback_or_retry(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            nonce = 'd' * 32
            sent = []
            def uncertain(value):
                sent.append(value)
                raise OSError('send uncertain')
            gates = CombinedRosterGates(root, nonce, uncertain)
            async def verify(*_):
                pass
            for phase in ('PRE_MARKER', 'BEFORE'):
                (root / (phase + '.ready')).write_text(nonce + '\n')
            await gates.qualify('PRE_MARKER', Client([]), verify)
            client = Client([dict(name='owned-' + nonce, current=False, module_count=0, thread_count=0)])
            with self.assertRaisesRegex(OSError, 'send uncertain'):
                await gates.qualify('BEFORE', client, verify)
            with self.assertRaisesRegex(ValueError, 'no replay'):
                await gates.qualify('BEFORE', client, verify)
            self.assertEqual(sent, [nonce])
            self.assertFalse((root / 'BEFORE.go').exists())
            self.assertFalse((root / 'BEFORE.permit').exists())

    async def test_abort_before_permit_is_terminal(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            nonce = 'c' * 32
            (root / 'PRE_MARKER.ready').write_text(nonce + '\n')
            gates = CombinedRosterGates(root, nonce, self.fail)
            client = Client([])
            async def aborted(*_):
                (root / 'scenario.abort').touch()
            with self.assertRaisesRegex(ValueError, 'aborted before permit'):
                await gates.qualify('PRE_MARKER', client, aborted)
            self.assertFalse((root / 'PRE_MARKER.go').exists())
            with self.assertRaisesRegex(ValueError, 'no replay'):
                await gates.qualify('PRE_MARKER', client, aborted)
            self.assertEqual(len(client.calls), 1)

    async def test_readback_refusal_cannot_publish_or_replay(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            nonce = 'b' * 32
            (root / 'PRE_MARKER.ready').write_text(nonce + '\n')
            gates = CombinedRosterGates(root, nonce, self.fail)
            client = Client([])
            async def refuse(*_):
                raise ValueError('mismatched context')
            with self.assertRaisesRegex(ValueError, 'mismatched context'):
                await gates.qualify('PRE_MARKER', client, refuse)
            self.assertFalse((root / 'PRE_MARKER.go').exists())
            with self.assertRaisesRegex(ValueError, 'no replay'):
                await gates.qualify('PRE_MARKER', client, refuse)
            self.assertEqual(len(client.calls), 1)
