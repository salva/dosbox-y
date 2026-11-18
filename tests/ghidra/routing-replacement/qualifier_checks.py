"""Read-only gates for the exact zero-native installed qualifier inputs."""
import hashlib
import json
import re


def _unique(pairs):
    out = {}
    for name, value in pairs:
        if name in out:
            raise ValueError(f'duplicate object field: {name}')
        out[name] = value
    return out


def _tool_index(tools):
    if not isinstance(tools, list) or len(tools) != 222:
        raise ValueError('expected 222 tools')
    out = {}
    for tool in tools:
        if not isinstance(tool, dict) or type(tool.get('name')) is not str:
            raise ValueError('invalid tool definition')
        name = tool['name']
        if name in out:
            raise ValueError(f'duplicate tool: {name}')
        # Canonical JSON comparison retains value types (unlike dict equality).
        out[name] = json.dumps(tool, sort_keys=True, separators=(',', ':'), allow_nan=False)
    return out


def exact_live_catalog(model, expected_path, expected_sha256):
    raw = expected_path.read_bytes()
    if hashlib.sha256(raw).hexdigest() != expected_sha256:
        raise ValueError('wrong offline catalog identity')
    expected = json.loads(raw, object_pairs_hook=_unique)
    index = _tool_index(expected['tools'])
    paths = [endpoint['path'] for endpoint in expected['debugger_endpoints']]
    if any(not re.fullmatch(r'/debugger/[a-z_]+', path) for path in paths):
        raise ValueError('invalid expected debugger paths')
    debugger = {path[1:].replace('/', '_') for path in paths}
    if len(paths) != 16 or len(debugger) != 16 or debugger != {n for n in index if n.startswith('debugger_')}:
        raise ValueError('wrong offline debugger subset')
    # Use the SDK's Python field names, as the offline producer does.
    # Only the outer cursor check is independent of tool serialization.
    live = model.model_dump(mode='json')
    if model.nextCursor is not None:
        raise ValueError('unexpected partial live catalog')
    observed = _tool_index(live.get('tools'))
    if observed != index:
        differing = sorted(n for n in index.keys() | observed.keys() if index.get(n) != observed.get(n))
        raise ValueError(f'live catalog definition mismatch: {differing}')


def require_marker(body, *, address, marker):
    """Require the exact retained plate comment; not a roster or substring match."""
    if type(marker) is not str or not marker.strip() or type(address) is not str or not address:
        raise ValueError('invalid expected fixture marker')
    if (body.get('address') != address or body.get('plate') != marker or
            body.get('comment') != marker or body.get('has_comment') is not True or
            any(kind not in body or body[kind] is not None for kind in ('pre', 'eol', 'post', 'repeatable'))):
        raise ValueError('owned marker readback mismatch')
