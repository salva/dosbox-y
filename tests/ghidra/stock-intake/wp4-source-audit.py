#!/usr/bin/env python3
"""Read-only binding. Args: pinned upstream root, t-b GUI catalog, DOSBox archive root."""
import json
import pathlib
import re
import sys
u, catalog, d = map(pathlib.Path, sys.argv[1:])
j = (u / 'src/main/java/com/xebyte/core/DebuggerService.java').read_text()
tools = [t for t in json.loads(catalog.read_text())['tools'] if t['name'].startswith('debugger_')]
routes = re.findall(r'@McpTool\(path = "(/debugger/[^\"]+)"', j)
assert len(routes) == len(tools) == 16
assert {'debugger_' + r.rsplit('/', 1)[1] for r in routes} == {t['name'] for t in tools}
for t in sorted(tools, key=lambda t: t['name']):
    path = '/debugger/' + t['name'][9:]
    start = j.index('@McpTool(path = "' + path + '"')
    end = j.find('@McpTool(', start + 1)
    body = j[start:end if end >= 0 else len(j)]
    method = re.search(r'public Response (\w+)\(', body).group(1)
    http = 'POST' if 'method = "POST"' in body.split('public Response')[0] else 'GET'
    print(json.dumps(dict(name=t['name'], path=path, http=http, java_method=method,
                         line=j[:start].count('\n')+1, inputSchema=t['inputSchema']), sort_keys=True))
actions = (d / 'contrib/ghidra/lua/actions.lua').read_text()
host = (d / 'contrib/ghidra/lua/host.lua').read_text()
assert 'DebuggeeRunningException' not in actions + host
assert "step_into={'step_into'" in actions
assert "step_over={" not in actions and "step_out={" not in actions
assert "native('wait',{timeout_ms=0}" in host
assert 'action.invokeAsync(false).get' in j
assert 'getSimpleName().equals("DebuggeeRunningException")' in j
print('PASS 16 exact catalog/source bindings; DOSBox into-only/fixed wait source assertions, not live acceptance')
