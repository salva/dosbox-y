"""Inert authored acceptance examples; no Ghidra, transport, or native effects."""
import json
import runpy
import unittest
from pathlib import Path

checker = runpy.run_path(str(Path(__file__).with_name('nested-docker-routing-replies.py')))


def text(raw):
    return {'isError': False, 'content': [{'type': 'text', 'text': raw}]}


class RoutingRepliesTest(unittest.TestCase):
    def test_positive_object_and_load(self):
        read = checker['positive_object']
        checker['require_loaded_all'](read(text('{"loaded":"all"}')))
        with self.assertRaises(ValueError):
            checker['require_loaded_all'](read(text('{"loaded":"function"}')))
        for raw in ('{"error":"No instance connected"}', '{"success":false}',
                    '{"loaded":"all","loaded":"other"}', '{"nested":{"x":1,"x":2}}',
                    '{"x":NaN}', 'null', '[]', '{'):
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                read(text(raw))
        for result in ({**text('{}'), 'isError': True}, {**text('{}'), 'isError': 0},
                       {'content': text('{}')['content'] * 2}, {'content': [{'type': 'image'}]}):
            with self.subTest(result=result), self.assertRaises(ValueError):
                read(result)

    def test_authoritative_instance(self):
        kw = {'pid': 42, 'project': 'debugger-only', 'locator': '/proof/project/debugger-only'}
        row = {'connected': True, 'transport': 'tcp', 'url': 'http://127.0.0.1:8089',
               'pid': kw['pid'], 'project': kw['project'], 'project_path': kw['locator']}
        check = checker['require_instance']
        check({'instances': [row]}, **kw)
        for rows in ([row, row], [row, {'url': row['url'], 'connected': False}],
                     [{k: row[k] for k in ('connected', 'url', 'transport')}],
                     [{**row, 'pid': True}], [{**row, 'connected': 1}],
                     [{**row, 'project_path': '/wrong'}], [{**row, 'transport': 'uds'}], [None]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                check({'instances': rows}, **kw)

    def test_project_exact_roster(self):
        kw = {'project': 'debugger-only', 'programs': ['/owned.bin'], 'tool_names': ['Debugger']}
        info = {'has_project': True, 'project_name': kw['project'], 'open_program_count': 1,
                'open_programs': ['/owned.bin'], 'running_tools': ['Debugger']}
        check = checker['require_project_info']
        check(checker['positive_object'](text(json.dumps(info))), **kw)
        for change in ({'has_project': False}, {'open_programs': ['/other.bin']},
                       {'open_program_count': True}, {'running_tools': ['Debugger', 'Debugger']},
                       {'running_tools': ['Debugger', 'CodeBrowser']}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                check({**info, **change}, **kw)

    def test_public_coordinates_do_not_establish_stop_truth(self):
        check = checker['require_debugger']
        idle = {'debugger_active': True, 'trace_active': False, 'open_traces': 0}
        check(idle, trace_active=False)
        with self.assertRaises(ValueError):
            check({**idle, 'open_traces': 1}, trace_active=False)
        live = {'debugger_active': True, 'trace_active': True, 'open_traces': 1,
                'trace_name': 'owned-trace', 'snap': 1, 'thread': 'cpu', 'target_connected': True,
                'execution_state': 'UNKNOWN'}
        kw = {'trace_active': True, 'trace': 'owned-trace', 'snap': 1, 'thread': 'cpu'}
        check(live, **kw)
        for change in ({'target_connected': False}, {'snap': True}, {'thread': 'other'},
                       {'open_traces': True}, {'trace_name': 'other'}):
            with self.subTest(change=change), self.assertRaises(ValueError):
                check({**live, **change}, **kw)


if __name__ == '__main__':
    unittest.main()
