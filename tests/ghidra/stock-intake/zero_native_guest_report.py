"""Project a fixed set of nonsecret receipts, never raw SDK payloads or logs."""
import hashlib
import json
import os
from pathlib import Path
import stat

ITEM_LIMIT = 1024
SOURCE_LIMIT = 8192
REPORT_LIMIT = 16384
PLAN_LIMIT = 8000000

# JSON receipts written by the supervisor (or atomically moved by the JVM).
FIELDS = {
    'ZERO_NATIVE_MODE': 'descriptor_sha256',
    'FINAL_INVENTORY_MATCH': 'descriptor_sha256',
    'LIVE_CATALOG_MATCH': 'expected_sha256 exact_equal next_cursor tools debugger_tools definitions_sha256',
    'SELECTOR_REFUSED': 'selector reason',
    'ACTIVE_CLIENT': 'pid argv exe start_ticks nonce',
    'ACTIVE_CLIENT_REAP': 'pid wait stdin_eof stdout_eof nonce start_ticks',
    'ACTIVE_CLIENT_REAP_CONSUMED': 'pid wait stdin_eof stdout_eof nonce start_ticks',
    'JVM_SPAWN': 'pid',
    'JVM_EXITED': 'pid code',
    'XVFB_EXITED': 'pid code',
    'X_AUTH': 'pid denied_without_cookie authenticated_round_trip',
}
SCALARS = ('JVM_CONTAINMENT_UNKNOWN', 'XVFB_CONTAINMENT_UNKNOWN')
TEXT = ('STATIC_FIXTURE', 'FIXTURE_DIRTY', 'FIXTURE_CLEAN', 'FIXTURE_CLOSE_CLEAN', 'ACTIVE_CLIENT_BOUND',
        'LOADED_extension', 'LOADED_launcher', 'TOOL_CLOSED_NORMAL', 'PROJECT_CLOSED_NORMAL',
        'MCP_CLOSED_NORMAL', 'FRONTEND_CLOSED_NORMAL', 'WATCHDOG_UNKNOWN')
ROUTE = 'pid start locator url nonce address frontendRegistrations runningTools openTraces traceActive'
MARKER = 'address plate comment has_comment pre eol post repeatable'
# For SDK receipts, separately project the request and the decoded reply. No
# arbitrary metadata, free-form errors, raw text, or unselected object fields.
CALLS = {
    'GROUP': ('group', '', 'load_tool_group'),
    'BEFORE-bytes': ('program address length', 'length hex', 'read_memory'),
    'BEFORE-seed': ('program address', MARKER, 'get_comment'),
    'BEFORE-write': ('program address comment type dry_run', 'status', 'set_comment'),
    'BEFORE-readback': ('program address', MARKER, 'get_comment'),
    'BEFORE-save': ('program', 'success saved', 'save_program'),
    'AFTER-readback': ('program address', MARKER, 'get_comment'),
}
for phase in ('BEFORE', 'AFTER'):
    CALLS[phase+'-instance'] = ('', 'instances', 'list_instances')
    CALLS[phase+'-project'] = ('', 'has_project project_name running_tools', 'get_project_info')
    CALLS[phase+'-debugger'] = ('', 'debugger_active trace_active open_traces', 'debugger_status')


class Oversize(ValueError):
    pass


def bounded(path, limit):
    # Nonblocking open avoids a FIFO hang; no symlink or non-regular reads.
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    with os.fdopen(fd, 'rb') as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode):
            raise ValueError('not a regular file')
        if st.st_size > limit:
            raise Oversize()
        data = f.read(limit + 1)
        if len(data) > limit:
            raise Oversize()
        return data


def unique(pairs):
    out = {}
    for key, value in pairs:
        if key in out:
            raise ValueError('duplicate JSON field')
        out[key] = value
    return out


def decode(raw):
    return json.loads(raw, object_pairs_hook=unique)


def select(obj, fields):
    if type(obj) is not dict:
        raise ValueError('expected object')
    return {key: obj[key] for key in fields.split() if key in obj}


def values(obj):
    # Called only after field projection. No nested object may sneak in via a
    # leaf field; only simple scalars or small scalar lists are expected there.
    for val in obj.values():
        seq = val if type(val) is list else [val]
        if len(seq) > 8:
            raise Oversize()
        if any(type(item) not in (int, bool, str, type(None)) for item in seq):
            raise ValueError('unexpected leaf type')
    return obj


def sdk(raw, name):
    wrapped = decode(raw)
    call = wrapped['value']
    args, fields, tool = CALLS[name]
    if call['tool'] != tool:
        raise ValueError('wrong tool')
    result = call['result']
    content = [c['text'] for c in result['content'] if c['type'] == 'text']
    if len(content) != 1:
        raise ValueError('wrong content shape')
    reply = decode(content[0])
    body = select(reply, fields)
    if 'instances' in body:
        rows = body.pop('instances')
        if type(rows) is not list or len(rows) > 8:
            raise Oversize()
        body['instances'] = [values(select(row, 'pid url connected project_path transport')) for row in rows]
    else:
        values(body)
    # Retain refusal shape without forwarding server strings.
    if type(wrapped['monotonic_ns']) is not int or type(result['isError']) is not bool:
        raise ValueError('unexpected SDK envelope')
    return {'monotonic_ns': wrapped['monotonic_ns'], 'tool': tool, 'args': values(select(call['args'], args)),
            'isError': result['isError'], 'application_error': bool(reply.get('error')), 'reply': body}


def wrapped_value(raw, name):
    obj = decode(raw)
    value = obj['value']
    if name in SCALARS:
        if type(value) is not int:
            raise ValueError('expected PID')
    else:
        value = values(select(value, FIELDS[name]))
    if type(obj['monotonic_ns']) is not int:
        raise ValueError('expected monotonic integer')
    return {'monotonic_ns': obj['monotonic_ns'], 'value': value}


def encode(obj):
    return json.dumps(obj, ensure_ascii=True, separators=(',', ':'), allow_nan=False).encode()


def observe(path, limit, project):
    try:
        value = project(bounded(path, limit))
        if len(encode(value)) > ITEM_LIMIT:
            raise Oversize()
        return {'status': 'present', 'value': value}
    except FileNotFoundError:
        return {'status': 'missing'}
    except Oversize:
        return {'status': 'oversize'}
    except (OSError, ValueError, KeyError, TypeError, RecursionError, OverflowError):
        return {'status': 'invalid'}


def receipt_report(root):
    gates = root/'receipts'
    receipts = {}
    for name in (*FIELDS, *SCALARS):
        receipts[name] = observe(gates/(name+'.json'), ITEM_LIMIT, lambda raw: wrapped_value(raw, name))
    for name in TEXT:
        receipts[name] = observe(gates/(name+'.receipt'), ITEM_LIMIT, lambda raw: raw.decode('utf-8'))
    for name in ('ROUTE_BEFORE', 'ROUTE_AFTER'):
        receipts[name] = observe(gates/(name+'.receipt'), ITEM_LIMIT, lambda raw: values(select(decode(raw), ROUTE)))
    for name in CALLS:
        receipts[name] = observe(gates/(name+'.json'), SOURCE_LIMIT, lambda raw: sdk(raw, name))
    plan = observe(root/'zero-native-offline-plan.json', PLAN_LIMIT, lambda raw: hashlib.sha256(raw).hexdigest())
    return {'schema': 1, 'plan': plan, 'receipts': receipts}


def render(report):
    raw = encode(report) + b'\n'
    if len(raw) <= REPORT_LIMIT:
        return raw
    # No prefix of a failed/oversized report may look like successful evidence.
    return encode({'schema': 1, 'status': 'oversize', 'limit_bytes': REPORT_LIMIT}) + b'\n'


def main():
    report = receipt_report(Path('/tmp/qualification'))
    report.update(loopback_only=sorted(p.name for p in Path('/sys/class/net').iterdir()) == ['lo'],
                  inet_empty={n: len((Path('/proc/net')/n).read_text().splitlines()) == 1
                              for n in ('tcp', 'tcp6', 'udp', 'udp6')},
                  x_socket_absent=not os.path.lexists('/tmp/.X11-unix/X292'),
                  x_lock_absent=not os.path.lexists('/tmp/.X292-lock'))
    print(render(report).decode(), end='')


if __name__ == '__main__':
    main()
