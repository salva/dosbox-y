"""Semantic checks at the application reply boundary, not isError alone."""
import json


def application(result):
    if result.isError:
        raise ValueError('MCP error')
    texts = [c.text for c in result.content if c.type == 'text']
    if len(texts) != 1:
        raise ValueError('expected one JSON application reply')
    value = json.loads(texts[0])
    if not isinstance(value, dict) or value.get('error') or value.get('success') is False:
        raise ValueError('application refusal: ' + repr(value))
    return value


def identity(instances, project, debugger, root, pid, active):
    expected = str(root / 'project' / 'combined')
    matches = [i for i in instances['instances'] if i.get('pid') == pid
               and i.get('project_path') == expected and i.get('connected') is True
               and i.get('url') == 'http://127.0.0.1:8089']
    if len(matches) != 1:
        raise ValueError('wrong instance routing')
    if not project.get('has_project') or project.get('project_name') != 'combined' or project.get('running_tools') != ['Debugger']:
        raise ValueError('wrong project/inner Debugger')
    if debugger.get('debugger_active') is not True or debugger.get('trace_active') is not active:
        raise ValueError('wrong debugger state')
