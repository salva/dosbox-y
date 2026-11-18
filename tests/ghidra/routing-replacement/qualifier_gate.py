"""Zero-native qualifier client gate. Requires a separate dispatch-side producer.

The supervisor must supply an installed MCP session and an independent witness
reader. Neither the client nor parsed response may author witness receipts.
"""
import hashlib
import json
from pathlib import Path

from qualifier_checks import require_marker


CALLS = ('list_instances', 'get_project_info', 'get_comment', 'debugger_status')
IDENTITY = {'run', 'phase', 'pid', 'start', 'server', 'scanner', 'provider',
            'project', 'locator', 'inner_tool'}


def require_receipt(receipt, identity, sequence, tool, reply_bytes):
    if set(identity) != IDENTITY or any(type(v) is not str or not v for v in identity.values()):
        raise ValueError('invalid retained witness identity')
    if identity['phase'] != 'zero-native' or type(sequence) is not int or sequence < 1:
        raise ValueError('invalid witness phase or sequence')
    expected = dict(identity, sequence=sequence, tool=tool,
                    reply_sha256=hashlib.sha256(reply_bytes).hexdigest())
    if (type(receipt) is not dict or set(receipt) != set(expected) or
            any(type(receipt[k]) is not type(v) or receipt[k] != v for k, v in expected.items())):
        raise ValueError('missing or mismatched dispatch receipt')


class Qualification:
    def __init__(self, root, identity, semantic):
        self.root = Path(root)
        self.identity = dict(identity)
        self.semantic = semantic
        self.accepted = []
        self.started = False
        self.complete = False

    async def run(self, client, *, catalog_check, witness, programs, tool_names, marker_program, marker_query, marker_address, marker):
        if self.started:
            raise ValueError('qualification cannot be replayed')
        self.started = True
        await client.initialize()
        load = await client.call_tool('load_tool_group', {'group': 'all'})
        self.raw('load', load)
        self.semantic.require_loaded_all(self.semantic.positive_object(load.model_dump(by_alias=True)))
        catalog = await client.list_tools()
        self.raw('catalog', catalog)
        catalog_check(catalog)
        for number, tool in enumerate(CALLS, 1):
            args = {'program': marker_program, 'address': marker_query} if tool == 'get_comment' else {}
            result = await client.call_tool(tool, args)
            self.raw(str(number), result)
            wire = result.model_dump(by_alias=True)
            body = self.semantic.positive_object(wire)
            # Bind to the exact response text, not SDK-specific serialization of
            # its MCP envelope. The dispatch producer must observe identical bytes.
            raw = wire['content'][0]['text'].encode('utf-8')
            receipt = await witness(number, tool)
            require_receipt(receipt, self.identity, number, tool, raw)
            if tool == 'list_instances':
                self.semantic.require_instance(body, pid=int(self.identity['pid']),
                                               project=self.identity['project'], locator=self.identity['locator'])
            elif tool == 'get_project_info':
                self.semantic.require_project_info(body, project=self.identity['project'],
                                                   programs=programs, tool_names=tool_names)
            elif tool == 'get_comment':
                require_marker(body, address=marker_address, marker=marker)
            else:
                self.semantic.require_debugger(body, trace_active=False)
            with (self.root / f'verified-{number}.json').open('x') as f:
                json.dump(receipt, f, sort_keys=True)
            self.accepted.append(receipt['reply_sha256'])
        self.complete = True

    def raw(self, name, model):
        raw = model.model_dump_json(by_alias=True).encode('utf-8')
        with (self.root / f'raw-{name}.json').open('xb') as f:
            f.write(raw)
        return raw

    def permit_close(self, *, client_exit, installed_identity_verified):
        if (not self.complete or len(self.accepted) != len(CALLS) or
                type(client_exit) is not int or client_exit != 0 or installed_identity_verified is not True):
            raise ValueError('normal-close prerequisites incomplete')
        for number, tool in enumerate(CALLS, 1):
            try:
                receipt = json.loads((self.root / f'verified-{number}.json').read_bytes())
                wire = json.loads((self.root / f'raw-{number}.json').read_bytes())
                self.semantic.positive_object(wire)
                raw = wire['content'][0]['text'].encode('utf-8')
                require_receipt(receipt, self.identity, number, tool, raw)
                if receipt['reply_sha256'] != self.accepted[number - 1]:
                    raise ValueError('receipt changed after validation')
            except (OSError, ValueError) as exc:
                raise ValueError('normal-close receipt missing or changed') from exc
        # Do not emit legacy BRIDGE_COMPLETE: the future owning JVM must
        # explicitly validate this receipt before its normal-close path.
        with (self.root / 'qualifier-close-permit.json').open('x') as f:
            json.dump(dict(self.identity, replies=self.accepted, client_exit=client_exit), f, sort_keys=True)
