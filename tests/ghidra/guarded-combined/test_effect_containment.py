"""Offline regressions; only an inert Python child or local doubles."""
import os
from pathlib import Path
import select
import subprocess as sp
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

import effect_contract as c
import effect_supervisor as s


class ProcessIdentity(unittest.TestCase):
    def test_actual_proc_lua_generated_values(self):
        with tempfile.TemporaryDirectory() as tmp:
            spec = dict(argv=[str(Path(sys.executable).resolve()), '-ISB', '-c',
                              'import sys; print("ready",flush=True); sys.stdin.read()'],
                        env={'LANG': 'C.UTF-8'}, cwd=tmp)
            key = 'DOSBOX_STARTUP_REMAINING_MS'
            for env, argv, port, ok in (
                ({}, [], None, True),
                ({key: '900'}, ['127.0.0.1', '9021'], 9021, True),
                ({}, ['127.0.0.1', '9021'], 9021, False),
                ({key: '0900'}, ['127.0.0.1', '9021'], 9021, False),
                ({key: '900', 'EXTRA': '1'}, ['127.0.0.1', '9021'], 9021, False),
                ({key: '900'}, ['127.0.0.1', '9022'], 9021, False),
                ({key: '900'}, ['127.0.0.1', '65536'], 65536, False),
            ):
                with self.subTest(env=env, argv=argv, port=port):
                    actual_env = dict(spec['env'], **env)
                    p = sp.Popen(spec['argv'] + argv, cwd=tmp, env=actual_env, stdin=sp.PIPE, stdout=sp.PIPE)
                    try:
                        self.assertTrue(select.select([p.stdout], [], [], 5)[0])
                        self.assertEqual(p.stdout.readline(), b'ready\n')
                        if ok:
                            receipt = c.process(p.pid, spec, parent=os.getpid(), lua_port=port)
                            self.assertEqual(receipt['env'], actual_env)
                            self.assertEqual(receipt['argv'], spec['argv'] + argv)
                            self.assertGreater(int(receipt['start_ticks']), 0)
                            for bad_spec, parent in ((spec, 0), (dict(spec, cwd='/'), os.getpid())):
                                with self.assertRaisesRegex(ValueError, 'actual process identity'):
                                    c.process(p.pid, bad_spec, parent=parent, lua_port=port)
                        else:
                            with self.assertRaises(ValueError):
                                c.process(p.pid, spec, parent=os.getpid(), lua_port=port)
                    finally:
                        try:
                            p.communicate(timeout=5)
                        except sp.TimeoutExpired:
                            p.kill()
                            p.communicate(timeout=5)
                    self.assertEqual(p.returncode, 0)


class Containment(unittest.TestCase):
    def test_receipt_collision_cannot_skip_reap(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(c, 'GATES', Path(tmp)):
            marker = Path(tmp)/'JVM_CONTAINMENT.json'
            marker.write_text('occupied')
            p = Mock(pid=900)
            p.wait.return_value = -9
            s.force_reap(p, 'JVM')
            p.kill.assert_called_once_with()
            p.wait.assert_called_once_with(timeout=10)
            self.assertEqual(marker.read_text(), 'occupied')

    def test_reap_timeout_unknown(self):
        p = Mock(pid=900)
        p.wait.side_effect = sp.TimeoutExpired('inert', 10)
        with patch.object(s, 'record') as record, self.assertRaises(sp.TimeoutExpired):
            s.force_reap(p, 'JVM')
        self.assertEqual(record.call_args.args[1]['owned_child_reap'], 'UNKNOWN')

    def test_abort_failure_cannot_skip_wait(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(c, 'GATES', Path(tmp)):
            p = Mock(pid=900)
            p.wait.return_value = 0
            with patch.object(Path, 'touch', side_effect=PermissionError), self.assertRaises(PermissionError):
                s.finish_jvm(p)
            p.wait.assert_called_once_with(timeout=45)

    def test_x_helper_timeout_has_bounded_reap(self):
        p = Mock(pid=900)
        p.communicate.side_effect = sp.TimeoutExpired('inert', 10)
        p.poll.return_value = None
        p.wait.return_value = -9
        with patch.object(s, 'child', return_value=p), patch.object(s, 'record'), \
                patch.object(c, 'process', return_value={'start_ticks':'1', 'exe':'/inert'}), \
                patch.object(s, 'fds', return_value={'0':'pipe:[1]', '1':'/dev/null', '2':'/dev/null'}), \
                self.assertRaises(sp.TimeoutExpired):
            s.helper({}, b'inert')
        p.wait.assert_called_once_with(timeout=10)
        p.stdin.close.assert_called_once_with()

    def test_early_clean_x_exit_not_normal(self):
        p = Mock(pid=900)
        p.poll.return_value = 0
        with patch.object(s, 'record') as record, self.assertRaisesRegex(ValueError, 'X absent'):
            s.finish_x(p, {}, {'pid': p.pid})
        record.assert_not_called()


if __name__ == '__main__':
    unittest.main()
