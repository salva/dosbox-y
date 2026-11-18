"""Independent receipt construction from an owning observer's exact exchange.

No transport or reference authority is supplied here. The owning harness must
supply an exchange observed on its retained listener and establish the tool and
project lifetime before using this function. Never pass SDK replies to it.
"""
from dataclasses import dataclass
import hashlib
import json

from qualifier_discovery import discovery_text
from qualifier_gate import CALLS, require_receipt

_ROUTES = ('/mcp/instance_info', '/get_project_info', '/get_comment', '/debugger/status')


@dataclass(frozen=True)
class Exchange:
    method: str
    path: str
    # Decoded query pairs, retaining repetitions and empty values.
    query: tuple[tuple[str, str], ...]
    status: int
    body: bytes


def receipt_for(identity, sequence, exchanges, *, program, address):
    if type(sequence) is not int or not 1 <= sequence <= len(CALLS):
        raise ValueError('unexpected qualifier call sequence')
    if len(exchanges) != 1 or type(exchanges[0]) is not Exchange:
        raise ValueError('expected one retained-listener exchange; no retry or fallback')
    exchange = exchanges[0]
    wanted_query = {'program': program, 'address': address} if sequence == 3 else {}
    if (exchange.method != 'GET' or exchange.path != _ROUTES[sequence - 1] or
            len(exchange.query) != len(wanted_query) or dict(exchange.query) != wanted_query or
            type(exchange.status) is not int or exchange.status != 200 or
            type(exchange.body) is not bytes or not 0 < len(exchange.body) <= 65536):
        raise ValueError('unexpected qualifier HTTP exchange')
    if sequence == 1:
        text = discovery_text(exchange.body, status=exchange.status, pid=int(identity['pid']),
                              project=identity['project'], locator=identity['locator'])
    else:
        text = exchange.body
        body = json.loads(text.decode('utf-8'))
        if type(body) is not dict or 'error' in body or body.get('success') is False:
            raise ValueError('nonpositive qualifier HTTP reply')
    tool = CALLS[sequence - 1]
    result = dict(identity, sequence=sequence, tool=tool,
                  reply_sha256=hashlib.sha256(text).hexdigest())
    require_receipt(result, identity, sequence, tool, text)
    return result
