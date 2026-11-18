import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

from qualifier_gate import CALLS, Qualification, require_receipt

spec = importlib.util.spec_from_file_location('semantics', Path(__file__).resolve().parents[1] / 'nested-docker-routing-replies.py')
semantics = importlib.util.module_from_spec(spec)
spec.loader.exec_module(semantics)
IDENTITY = dict(run='owned-run', phase='zero-native', pid='42', start='start1',
                server='s', scanner='scan', provider='p', project='debugger-only',
                locator='/owned/debugger-only', inner_tool='inner')


class Model:
    def __init__(self, value):
        self.value = value

    def model_dump(self, **kwargs):
        return self.value

    def model_dump_json(self, **kwargs):
        return json.dumps(self.value)


def reply(body):
    return Model({'content': [{'type': 'text', 'text': json.dumps(body)}]})


class Client:
    def __init__(self):
        self.results = {
            'load_tool_group': reply({'loaded': 'all'}),
            'list_instances': reply({'instances': [dict(connected=True, pid=42, transport='tcp',
                url='http://127.0.0.1:8089', project='debugger-only', project_path=IDENTITY['locator'])]}),
            'get_project_info': reply(dict(has_project=True, project_name='debugger-only',
                open_programs=['/marker'], open_program_count=1, running_tools=['Debugger'])),
            'get_comment': reply(dict(address='0100', plate='owned-plate', comment='owned-plate',
                has_comment=True, pre=None, eol=None, post=None, repeatable=None)),
            'debugger_status': reply(dict(debugger_active=True, trace_active=False, open_traces=0)),
        }
        self.calls = []

    async def initialize(self):
        pass

    async def list_tools(self):
        return Model({'tools': ['inert catalog']})

    async def call_tool(self, tool, args):
        self.calls.append((tool, args))
        return self.results[tool]


class GateTests(unittest.IsolatedAsyncioTestCase):
    async def exercise(self, update=None, body=None, target='get_project_info', omit=False):
        with tempfile.TemporaryDirectory() as tmp:
            gate = Qualification(tmp, IDENTITY, semantics)
            client = Client()
            if body is not None:
                client.results[target] = Model(body)
            permit = Path(tmp, 'qualifier-close-permit.json')

            async def receipts(n, t):
                if t == target and omit:
                    return None
                raw = client.results[t].value['content'][0]['text'].encode('utf-8')
                return (dict(IDENTITY, sequence=n, tool=t, reply_sha256=hashlib.sha256(raw).hexdigest())
                        | (update if t == target and update else {}))

            def catalog(model):
                self.assertEqual(model.value, {'tools': ['inert catalog']})

            marker_args = {'program': '/marker', 'address': '0x100'}
            kwargs = dict(catalog_check=catalog, witness=receipts, programs=['/marker'], tool_names=['Debugger'],
                          marker_program='/marker', marker_query='0x100', marker_address='0100', marker='owned-plate')
            if update or omit or body is not None:
                with self.assertRaises(ValueError):
                    await gate.run(client, **kwargs)
                self.assertFalse(permit.exists())
                self.assertNotIn(('debugger_status', {}), client.calls)
                with self.assertRaises(ValueError):
                    gate.permit_close(client_exit=0, installed_identity_verified=True)
            else:
                await gate.run(client, **kwargs)
                self.assertEqual(client.calls, [('load_tool_group', {'group': 'all'}),
                    *((n, marker_args if n == 'get_comment' else {}) for n in CALLS)])
                self.assertFalse(permit.exists())
                for code, installed in ((1, True), (False, True), (0, False)):
                    with self.assertRaises(ValueError):
                        gate.permit_close(client_exit=code, installed_identity_verified=installed)
                receipt = Path(tmp, 'verified-2.json')
                retained = receipt.read_bytes()
                receipt.unlink()
                with self.assertRaisesRegex(ValueError, 'missing or changed'):
                    gate.permit_close(client_exit=0, installed_identity_verified=True)
                self.assertFalse(permit.exists())
                receipt.write_bytes(retained)
                gate.permit_close(client_exit=0, installed_identity_verified=True)
                self.assertEqual(len(json.loads(permit.read_bytes())['replies']), len(CALLS))
            with self.assertRaisesRegex(ValueError, 'cannot be replayed'):
                await gate.run(client, **kwargs)
            self.assertFalse(Path(tmp, 'BRIDGE_COMPLETE.receipt').exists())

    async def test_positive(self):
        await self.exercise()

    async def test_missing_stale_swapped_substitution(self):
        await self.exercise(omit=True)
        for key, value in {'run': 'earlier', 'phase': 'combined', 'pid': '43', 'start': 'old',
                           'server': 'different', 'scanner': 'different', 'provider': 'different',
                           'project': 'combined', 'locator': '/wrong', 'inner_tool': 'front',
                           'tool': 'debugger_status', 'sequence': 3, 'reply_sha256': '0'*64}.items():
            with self.subTest(key=key):
                await self.exercise(update={key: value})
        with self.assertRaises(ValueError):
            require_receipt({}, {}, 1, 'list_instances', b'{}')

    async def test_bad_wire_and_bad_semantics(self):
        for value in ({'content': []}, reply({'error': 'not connected'}).value,
                      reply({'has_project': True, 'project_name': 'wrong'}).value,
                      {'content': [{'type': 'text', 'text': '{bad'}]}):
            await self.exercise(body=value)
        await self.exercise(body=reply({'error': 'not connected'}).value, target='load_tool_group')

    async def test_right_receipt_wrong_marker(self):
        valid = Client().results['get_comment'].value
        for mutation in ({'address': '0200'}, {'plate': 'different'}, {'has_comment': 1},
                         {'comment': 'owned-plate suffix'}, {'pre': 'unexpected'}):
            body = json.loads(valid['content'][0]['text']) | mutation
            with self.subTest(mutation=mutation):
                await self.exercise(body=reply(body).value, target='get_comment')


if __name__ == '__main__':
    unittest.main()
