"""Exercise the comparator against the exact offline SDK model and mutations."""
import copy
import json
import os
from pathlib import Path
import unittest

from mcp.types import ListToolsResult
from qualifier_checks import exact_live_catalog

SHA = '4942cddba4246270de58bc88144b4263b1c53ab08a4373adc6b35e449373d4ae'


class CatalogTests(unittest.TestCase):
    def test_exact_offline_sdk_shape_and_mutations(self):
        path = Path(os.environ['QUALIFIER_TEST_CATALOG'])
        tools = json.loads(path.read_bytes())['tools']

        def check(rows, **extra):
            model = ListToolsResult.model_validate(dict(tools=rows, **extra))
            wire = model.model_dump_json(by_alias=True, exclude_none=True)
            exact_live_catalog(ListToolsResult.model_validate_json(wire), path, SHA)

        check(tools)
        check(list(reversed(tools)))
        with self.assertRaisesRegex(ValueError, 'partial live catalog'):
            check(tools, nextCursor='later')
        with self.assertRaisesRegex(ValueError, 'expected 222'):
            check(tools[:-1])
        with self.assertRaisesRegex(ValueError, 'duplicate tool'):
            check(tools[:-1] + tools[:1])
        for prefix in ('debugger_', 'get_comment'):
            changed = copy.deepcopy(tools)
            entry = next(tool for tool in changed if tool['name'].startswith(prefix))
            entry['inputSchema']['title'] += '-changed'
            with self.assertRaisesRegex(ValueError, 'definition mismatch'):
                check(changed)
        with self.assertRaisesRegex(ValueError, 'wrong offline catalog identity'):
            exact_live_catalog(ListToolsResult(tools=[]), path, '0'*64)
