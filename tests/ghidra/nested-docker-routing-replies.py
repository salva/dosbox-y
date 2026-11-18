"""Offline assertions for positive installed-bridge routing replies.

These establish reply semantics, not dispatch identity. The caller must still
correlate each raw call with the independent in-process witness.
"""
import json


def _unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate JSON key: {key}')
        result[key] = value
    return result


def _invalid_constant(value):
    raise ValueError(f'invalid JSON constant: {value}')


def positive_object(reply):
    """Consume the MCP wire-shaped result (not an already decoded app object)."""
    if type(reply) is not dict or reply.get('isError', False) is not False:
        raise ValueError('invalid or refused MCP result')
    content = reply.get('content')
    if type(content) is not list or len(content) != 1:
        raise ValueError('expected exactly one result item')
    item = content[0]
    if type(item) is not dict or item.get('type') != 'text' or type(item.get('text')) is not str:
        raise ValueError('expected a text result item')
    body = json.loads(item['text'], object_pairs_hook=_unique_object, parse_constant=_invalid_constant)
    if type(body) is not dict or 'error' in body or body.get('success') is False:
        raise ValueError('invalid or refused application result')
    return body


def require_loaded_all(body):
    if body.get('loaded') != 'all':
        raise ValueError('all tool groups did not load')


def require_instance(body, *, pid, project, locator):
    url = 'http://127.0.0.1:8089'
    if type(pid) is not int or pid <= 0 or not project or not locator:
        raise ValueError('invalid witness identity')
    rows = body.get('instances')
    if type(rows) is not list or any(type(row) is not dict for row in rows):
        raise ValueError('invalid instance roster')
    connected = [row for row in rows if row.get('connected') is True]
    if len(connected) != 1:
        raise ValueError('expected one authoritative connected instance')
    row = connected[0]
    if (row.get('transport') != 'tcp' or row.get('url') != url or
            type(row.get('pid')) is not int or row['pid'] != pid or
            row.get('project') != project or row.get('project_path') != locator):
        raise ValueError('connected instance does not match witness')
    if any(other is not row and (other.get('url') == url or other.get('pid') == pid or
                                 other.get('project_path') == locator) for other in rows):
        raise ValueError('conflicting instance identity')


def require_project_info(body, *, project, programs, tool_names):
    expected_programs = sorted(programs)
    expected_tools = sorted(tool_names)
    if not project or expected_tools.count('Debugger') != 1:
        raise ValueError('invalid witness project/roster')
    if body.get('has_project') is not True or body.get('project_name') != project:
        raise ValueError('unexpected project')
    for field, expected in (('open_programs', expected_programs), ('running_tools', expected_tools)):
        actual = body.get(field)
        if type(actual) is not list or any(type(item) is not str for item in actual) or sorted(actual) != expected:
            raise ValueError(f'unexpected {field}')
    count = body.get('open_program_count')
    if type(count) is not int or count != len(expected_programs):
        raise ValueError('unexpected open program count')


def require_debugger(body, *, trace_active, trace=None, snap=None, thread=None):
    if (type(trace_active) is not bool or body.get('debugger_active') is not True or
            body.get('trace_active') is not trace_active):
        raise ValueError('unexpected debugger/trace activity')
    count = body.get('open_traces')
    if type(count) is not int or count != int(trace_active):
        raise ValueError('unexpected open trace count')
    if trace_active and (not trace or not thread or type(snap) is not int or
                         body.get('trace_name') != trace or body.get('thread') != thread or
                         type(body.get('snap')) is not int or body['snap'] != snap or
                         body.get('target_connected') is not True):
        raise ValueError('unexpected public trace coordinates')
