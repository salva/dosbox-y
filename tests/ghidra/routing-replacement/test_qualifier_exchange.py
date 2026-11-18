from dataclasses import replace
import hashlib
import unittest

from qualifier_exchange import Exchange, receipt_for


class ExchangeTests(unittest.TestCase):
    def test_binds_exact_marker_route_query_and_body(self):
        identity = dict(run='r', phase='zero-native', pid='1', start='s', server='srv',
                        scanner='scan', provider='p', project='Owned', locator='/owned/Owned',
                        inner_tool='dbg')
        body = b'{"plate":"owned"}\n'
        exchange = Exchange('GET', '/get_comment', (('program', '/TINY.COM'), ('address', '0100')), 200, body)

        def bind(*rows):
            return receipt_for(identity, 3, rows, program='/TINY.COM', address='0100')

        self.assertEqual(bind(exchange), dict(identity, sequence=3, tool='get_comment',
                                              reply_sha256=hashlib.sha256(body).hexdigest()))
        self.assertNotEqual(bind(exchange), bind(replace(exchange, body=body.rstrip())))
        for change in (dict(method='POST'), dict(path='/debugger/status'), dict(status=503),
                       dict(query=(('program', '/TINY.COM'), ('program', '/TINY.COM'), ('address', '0100'))),
                       dict(query=(('program', '/OTHER.COM'), ('address', '0100'))),
                       dict(body=b'{"error":"not owned"}')):
            with self.subTest(change=change), self.assertRaises(ValueError):
                bind(replace(exchange, **change))
        for rows in ((), (exchange, exchange)):
            with self.assertRaises(ValueError):
                bind(*rows)
