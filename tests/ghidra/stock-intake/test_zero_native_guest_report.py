import json
from pathlib import Path
import tempfile
import unittest

import zero_native_guest_report as report


class ReceiptReportTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.gates = self.root/'receipts'
        self.gates.mkdir()

    def put(self, name, value):
        (self.gates/(name+'.json')).write_text(json.dumps({'monotonic_ns': 42, 'value': value}))

    def call(self, tag, args, body):
        self.put(tag, {'tool': report.CALLS[tag][2], 'args': args, 'result': {
            'content': [{'type': 'text', 'text': json.dumps(body)}], 'isError': False,
            '_meta': {'private': 'NEVER_EXPORT'}}})

    def read(self):
        return json.loads(report.render(report.receipt_report(self.root)))

    def test_projects_semantics_without_raw_traffic(self):
        client = {'pid': 123, 'nonce': 'unit-test', 'start_ticks': '456'}
        self.put('ACTIVE_CLIENT', dict(client, exe='/usr/bin/python3.12', argv=['/installed/bridge-mcp-ghidra'],
                                       private='NEVER_EXPORT'))
        self.put('ACTIVE_CLIENT_REAP_CONSUMED', dict(client, wait=0, stdin_eof=True, stdout_eof=True))
        self.call('BEFORE-save', {'program': '/routing.com', 'other': 'NEVER_EXPORT'},
                  {'success': True, 'saved': False, 'message': 'NEVER_EXPORT'})
        self.call('BEFORE-instance', {}, {'instances': [{'pid': 321, 'project_path': '/owned/combined',
                  'connected': True, 'private': 'NEVER_EXPORT'}]})
        self.put('NEGATIVE-selector', 'NEVER_EXPORT')
        self.put('SELECTOR_REFUSED', {'selector': '/absent-unit-test.com', 'reason': 'Program not found'})
        (self.gates/'TOOL_CLOSED_NORMAL.receipt').write_text('test closure')
        (self.gates/'xvfb.out').write_text('NEVER_EXPORT')
        observed = self.read()['receipts']
        self.assertNotIn('NEVER_EXPORT', json.dumps(observed))
        self.assertEqual(observed['BEFORE-save']['value']['reply'], {'success': True, 'saved': False})
        self.assertEqual(observed['BEFORE-instance']['value']['reply']['instances'][0]['pid'], 321)
        self.assertEqual(observed['ACTIVE_CLIENT_REAP']['status'], 'missing')
        self.assertEqual(observed['ACTIVE_CLIENT_REAP_CONSUMED']['value']['value'],
                         dict(client, wait=0, stdin_eof=True, stdout_eof=True))
        self.assertEqual(observed['SELECTOR_REFUSED']['value']['value']['selector'], '/absent-unit-test.com')
        self.assertEqual(observed['TOOL_CLOSED_NORMAL']['value'], 'test closure')

    def test_missing_oversize_and_invalid_are_distinct(self):
        (self.gates/'FIXTURE_DIRTY.receipt').write_bytes(b'x'*(report.ITEM_LIMIT+1))
        (self.gates/'ACTIVE_CLIENT.json').write_text('{"value": 1, "value": 2}')
        (self.gates/'FIXTURE_CLEAN.receipt').symlink_to(self.gates/'FIXTURE_DIRTY.receipt')
        (self.gates/'BEFORE-bytes.json').write_bytes(b'x'*(report.SOURCE_LIMIT+1))
        self.call('BEFORE-seed', {}, {'plate': 'x'*report.ITEM_LIMIT})
        observed = self.read()['receipts']
        for name, status in [('FIXTURE_DIRTY', 'oversize'), ('ACTIVE_CLIENT', 'invalid'),
                             ('FIXTURE_CLEAN', 'invalid'), ('BEFORE-bytes', 'oversize'),
                             ('BEFORE-seed', 'oversize'), ('FRONTEND_CLOSED_NORMAL', 'missing')]:
            self.assertEqual(observed[name], {'status': status})

    def test_aggregate_cap_has_no_partial_positive_report(self):
        for name in report.TEXT:
            (self.gates/(name+'.receipt')).write_text('x'*1000)
        for name in ('BEFORE-seed', 'BEFORE-readback', 'AFTER-readback', 'BEFORE-write', 'BEFORE-bytes', 'GROUP'):
            args, fields, _ = report.CALLS[name]
            if fields:
                self.call(name, {}, {fields.split()[0]: 'x'*800})
            else:
                self.call(name, {args.split()[0]: 'x'*800}, {})
        raw = report.render(report.receipt_report(self.root))
        self.assertLessEqual(len(raw), report.REPORT_LIMIT)
        self.assertEqual(json.loads(raw), {'schema': 1, 'status': 'oversize', 'limit_bytes': report.REPORT_LIMIT})


if __name__ == '__main__':
    unittest.main()
