"""Semantic checks for the installed debugger_traces retained read; no effects."""
import json
import re


def _unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('duplicate trace-list field')
        result[key] = value
    return result


def require_traces(result, *, marker=None, native=None, modules=None, threads=None):
    if result.isError:
        raise ValueError('MCP error')
    if len(result.content) != 1 or result.content[0].type != 'text':
        raise ValueError('expected exactly one trace-list reply')
    expect = {}
    if marker is not None:
        if not re.fullmatch(r'owned-[0-9a-f]{32}', marker):
            raise ValueError('not an owned marker')
        expect[marker] = (False, 0, 0)
    if native is not None:
        if not native or native in expect or type(modules) is not int or modules < 1 or threads != 1:
            raise ValueError('invalid independent native trace expectation')
        expect[native] = (True, modules, threads)
    rows = json.loads(result.content[0].text, object_pairs_hook=_unique)
    if not isinstance(rows, list) or len(rows) != len(expect):
        raise ValueError('wrong trace-list cardinality')
    for row in rows:
        if not isinstance(row, dict) or set(row) != {'name', 'current', 'module_count', 'thread_count'}:
            raise ValueError('wrong trace-list row shape')
        name = row['name']
        if not isinstance(name, str) or name not in expect:
            raise ValueError('wrong or duplicate trace')
        current, modules, threads = expect.pop(name)
        if (row['current'] is not current or type(row['module_count']) is not int or
            type(row['thread_count']) is not int or row['module_count'] != modules or
            row['thread_count'] != threads):
            raise ValueError('wrong trace context or retained counts')
    return rows
