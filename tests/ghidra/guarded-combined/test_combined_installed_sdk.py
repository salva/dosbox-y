"""Synthetic application-boundary checks; no SDK, JVM, server, or native process."""
import json
from types import SimpleNamespace
import unittest

from combined_installed_sdk import ADDRESS, static_during


class StaticDuringTest(unittest.IsolatedAsyncioTestCase):
    async def exercise(self, fault=None):
        nonce = 'a' * 32
        tags = []

        def marker(prefix):
            value = 'Owned ' + prefix + ' ' + nonce
            return dict(address=ADDRESS, plate=value, comment=value, has_comment=True,
                        pre=None, eol=None, post=None, repeatable=None)

        pair = dict(name='OwnedPair', size=2, fields=[dict(name=name, offset=i, size=1, type='byte')
                                                     for i, name in enumerate(('value', 'flag'))])
        bodies = dict(disassembly={'instructions_total': 2, 'instructions': [
            dict(mnemonic='MOV', length=3, bytes='b83412'), dict(mnemonic='JMP', length=2, bytes='ebfe')]},
            function=dict(success=True, function_name='owned_entry', body_size=5),
            analysis=dict(success=True, program='routing.com', total_functions=1),
            layout=pair, edit=dict(status='success'), save=dict(success=True, saved=True),
            close=dict(success=True, name='/routing.com', closed_count=1),
            open=dict(success=True, path='/routing.com', auto_analyzed=False, read_only=False, function_count=1))
        bodies.update({'seed': marker('seed'), 'create-struct': dict(name='OwnedPair', field_count=2, size=2),
                       'edit-readback': marker('write'), 'reopened-plate': marker('write'), 'reopened-layout': pair})
        if fault == 'noop-save':
            bodies['save']['saved'] = False
        if fault == 'noop-close':
            bodies['close']['closed_count'] = 0
        if fault == 'wrong-reopen':
            bodies['reopened-plate'] = marker('seed')

        async def raw(tag, tool, args):
            tags.append(tag)
            self.assertEqual(tool, 'get_comment')
            self.assertEqual(args['program'], '/absent-' + nonce + '.com')
            return SimpleNamespace(isError=False, content=[SimpleNamespace(type='text', text=json.dumps({
                'error': 'Program not found: ' + args['program']}))])

        async def call(tag, tool, args):
            tags.append(tag)
            self.assertEqual(args.get('program', args.get('path', args.get('name'))), '/routing.com')
            return bodies[tag.removeprefix('DURING-')]

        if fault:
            with self.assertRaisesRegex(ValueError, 'no replay'):
                await static_during(call, raw, nonce)
        else:
            await static_during(call, raw, nonce)
        return tags

    async def test_order_and_full_readback(self):
        self.assertEqual(await self.exercise(), ['DURING-' + name for name in (
            'seed', 'refusal', 'disassembly', 'function', 'analysis', 'create-struct', 'layout', 'edit',
            'edit-readback', 'save', 'close', 'open', 'reopened-plate', 'reopened-layout')])

    async def test_claimed_success_does_not_advance_past_noop(self):
        for fault, last in [('noop-save', 'save'), ('noop-close', 'close'), ('wrong-reopen', 'reopened-plate')]:
            with self.subTest(fault=fault):
                self.assertEqual((await self.exercise(fault))[-1], 'DURING-' + last)
