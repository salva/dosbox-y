"""Offline tests: shape, count and visibility controls; no server."""
import json
from types import SimpleNamespace as NS
import unittest

from trace_replies import require_traces


class TraceRepliesTest(unittest.TestCase):
    marker = 'owned-' + 'e' * 32
    native = dict(name='R1', current=True, module_count=1, thread_count=1)

    @staticmethod
    def reply(rows):
        return NS(isError=False, content=[NS(type='text', text=json.dumps(rows))])

    def test_positive_and_removal_control(self):
        marker = dict(name=self.marker, current=False, module_count=0, thread_count=0)
        self.assertEqual(require_traces(self.reply([])), [])
        self.assertEqual(require_traces(self.reply([marker]), marker=self.marker), [marker])
        rows = [marker, self.native]
        args = dict(native='R1', modules=1, threads=1)
        self.assertEqual(require_traces(self.reply(rows), marker=self.marker, **args), rows)
        self.assertEqual(require_traces(self.reply([self.native]), **args), [self.native])
        with self.assertRaises(ValueError):
            require_traces(self.reply(rows), **args)

    def test_duplicate_json_field_cannot_override_negative_control(self):
        reply = self.reply([])
        reply.content[0].text = ('[{"name":"wrong","name":"' + self.marker +
                                 '","current":false,"module_count":0,"thread_count":0}]')
        with self.assertRaisesRegex(ValueError, 'duplicate trace-list field'):
            require_traces(reply, marker=self.marker)

    def test_wrong_context_or_shape(self):
        marker = dict(name=self.marker, current=False, module_count=0, thread_count=0)
        args = dict(marker=self.marker, native='R1', modules=1, threads=1)
        for rows in ([], [marker, marker], [marker, dict(self.native, current=False)],
                     [marker, dict(self.native, module_count=True)],
                     [marker, dict(self.native, omitted=False)],
                     [dict(marker, name='owned-' + 'f' * 32), self.native]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                require_traces(self.reply(rows), **args)
        bad = self.reply([marker, self.native])
        bad.isError = True
        with self.assertRaises(ValueError):
            require_traces(bad, **args)


if __name__ == '__main__':
    unittest.main()
