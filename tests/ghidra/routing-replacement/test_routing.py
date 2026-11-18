"""New offline routing regression; not the historical reviewed test bytes."""
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

import admission as a
from routing_checks import REQUIRED, require_catalog, require_project


class Routing(unittest.TestCase):
    def test_actual_catalog_and_negative_rosters(self):
        plan = a.load(Path(os.environ['ROUTING_TEST_PLAN']))
        payload = json.loads(Path(plan['catalog']['path']).read_text())
        tools = payload['tools'] if isinstance(payload, dict) else payload
        names = [tool['name'] for tool in tools]
        require_catalog(names)
        self.assertIn('list_project_files', names)
        for required in sorted(REQUIRED):
            wrong = ['nonexistent_alias' if n == required else n for n in names]
            for bad in (wrong, names[:-1], names + [names[0]], names[:-1] + [names[0]]):
                with self.assertRaisesRegex(ValueError, 'full catalog'):
                    require_catalog(bad)

    def test_owned_plan_and_explicit_bridge_selector(self):
        plan = a.load(Path(os.environ['ROUTING_TEST_PLAN']))
        bridge = Path(plan['paths']['bridge'])
        project = json.loads(bridge.with_name('routing.json').read_text())
        mode = os.environ['ROUTING_TEST_MODE']
        expected = {'qualifier': 'debugger-only', 'combined': 'combined'}[mode]
        opposite = {'qualifier': 'combined', 'combined': 'qualifier'}[mode]
        self.assertEqual(project, {'project': expected})
        require_project({'routing': project}, mode)
        with self.assertRaisesRegex(ValueError, 'project mismatch'):
            require_project({'routing': project}, opposite)
        # Execute the exact entrypoint with inert providers. No installed CLI,
        # discovery, bridge transport, descriptor admission or application.
        seen = []
        cli = types.ModuleType('bridge_mcp_ghidra.cli')
        cli.main = lambda: seen.append((tuple(sys.argv), os.environ['GHIDRA_MCP_PIN_URL']))
        fake = types.ModuleType('admission')
        fake.arguments = lambda args: tuple(args)
        fake.verify = lambda descriptor: self.assertIs(descriptor, inert)
        fake.python_receipt = lambda descriptor: {'offline': True}
        with tempfile.TemporaryDirectory() as tmp:
            inert = {'paths': {'gates': tmp, 'bridge': str(bridge)}}
            fake.load = lambda args: inert
            env = plan['environment']
            self.assertEqual(env['GHIDRA_MCP_PIN_URL'], '1')
            self.assertIn('http://127.0.0.1:8089', env.values())
            with patch.dict(os.environ, env, clear=True), patch.dict(sys.modules, {
                'admission': fake, 'bridge_mcp_ghidra': types.ModuleType('bridge_mcp_ghidra'),
                'bridge_mcp_ghidra.cli': cli,
            }):
                runpy.run_path(str(bridge), run_name='__main__')
            self.assertEqual(seen, [(('bridge-mcp-ghidra', '--project', expected), '1')])
            self.assertEqual(json.loads((Path(tmp) / 'PYTHON_LOADED.receipt').read_text()), {'offline': True})


if __name__ == '__main__':
    unittest.main()
