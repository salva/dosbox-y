import json
import unittest

from qualifier_discovery import discovery_text


class DiscoveryTests(unittest.TestCase):
    def test_pinned_transform_and_refusals(self):
        source = dict(pid=21, server_kind='gui', project='Owned', project_path='/owned/Owned',
                      programs=[dict(name='TINY.COM', path='/TINY.COM', open=True)], tcp_port=8089)
        expected = dict(transport='tcp', url='http://127.0.0.1:8089', discovery='active-tcp',
                        project='Owned', pid=21, server_kind='gui', project_path='/owned/Owned',
                        tcp_port=8089, connected=True, program_count=1, open_programs=['/TINY.COM'])

        def transform(value, status=200):
            return discovery_text(json.dumps(value).encode(), status=status,
                                  pid=21, project='Owned', locator='/owned/Owned')

        self.assertEqual(json.dumps({'instances': [expected]}, indent=2).encode(), transform(source))
        for mutation in (dict(pid=22), dict(connected=True), dict(programs=[]),
                         dict(project_path='/other/Owned'), dict(data=source)):
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                transform(source | mutation)
        with self.assertRaises(ValueError):
            transform(source, 404)
