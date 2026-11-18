"""Transport tests with inert SDK-shaped wire replies, not routing witnesses."""
from pathlib import Path
import sys
import tempfile
import unittest

from qualifier_process import run_installed_bridge

CHILD = '''
import json, sys
for line in sys.stdin:
    msg = json.loads(line)
    if 'id' not in msg:
        continue
    if msg['method'] == 'initialize':
        result = {'protocolVersion': msg['params']['protocolVersion'], 'capabilities': {},
                  'serverInfo': {'name': 'inert', 'version': '1'}}
    else:
        result = {'tools': []}
    print(json.dumps(dict(jsonrpc='2.0', id=msg['id'], result=result)), flush=True)
'''


class TransportTests(unittest.IsolatedAsyncioTestCase):
    async def exercise(self, tail):
        with tempfile.TemporaryDirectory() as tmp:
            child = Path(tmp) / 'inert.py'
            child.write_text(CHILD + tail)
            paths = dict(python=sys.executable, bridge=str(child), project=tmp)

            async def operation(session):
                await session.initialize()
                return await session.list_tools()

            with (Path(tmp) / 'err').open('w') as err:
                return await run_installed_bridge(dict(paths=paths, environment={}), child, operation, err)

    async def test_normal_eof_and_wait(self):
        result, receipt = await self.exercise('')
        self.assertEqual(result.tools, [])
        self.assertEqual(receipt, dict(pid=receipt['pid'], wait=0, stdin_eof=True, stdout_eof=True))
        self.assertGreater(receipt['pid'], 0)
        # Direct child has already been waited for, not merely signalled.
        import os
        with self.assertRaises(ChildProcessError):
            os.waitpid(receipt['pid'], os.WNOHANG)

    async def test_nonzero_exit(self):
        with self.assertRaises(ExceptionGroup) as caught:
            await self.exercise('sys.exit(7)\n')
        self.assertIn('wait=7', str(caught.exception.exceptions[0]))

    async def test_incomplete_final_frame(self):
        with self.assertRaises(ExceptionGroup) as caught:
            await self.exercise('sys.stdout.write("{")\n')
        self.assertIn('partial JSON-RPC frame', str(caught.exception.exceptions[0]))
