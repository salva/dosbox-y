import json
from types import SimpleNamespace
import unittest

from owned_marker_sdk import NO_TRACE, require_memory


class MarkerMemory(unittest.TestCase):
    address = '0000:0120'
    nonce = '1032547698badcfe0123456789abcdef'

    def check(self, text, is_error, active):
        return require_memory(SimpleNamespace(isError=is_error,
            content=[SimpleNamespace(type='text', text=text)]), self.address, self.nonce, active)

    def test_positive_and_contrast(self):
        body = json.dumps(dict(address=self.address, size=16, hex=self.nonce))
        refusal = 'Error executing tool debugger_read_memory: ' + NO_TRACE
        self.check(body, False, True)
        self.check(refusal, True, False)
        for text, error, active in [(body, False, False), (refusal, True, True),
            (refusal + ' extra', True, False), (json.dumps({'error': NO_TRACE}), False, False),
            (body.replace(self.nonce, '00' * 16), False, True),
            (body.replace(self.address, '0000:0121'), False, True),
            (body.replace('16', '15', 1), False, True),
            (body[:-1] + ', "size":16}', False, True)]:
            with self.subTest(text=text, error=error, active=active), self.assertRaises(ValueError):
                self.check(text, error, active)


if __name__ == '__main__':
    unittest.main()
