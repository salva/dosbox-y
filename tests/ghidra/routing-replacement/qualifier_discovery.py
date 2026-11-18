"""Transform independently observed pinned instance-info bytes, never SDK replies."""
import json

URL = 'http://127.0.0.1:8089'


def _unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('duplicate instance-info key')
        result[key] = value
    return result


def discovery_text(raw, *, status, pid, project, locator):
    """Strict tiny-project subset of pinned discover_active_tcp_instance + summary.

    Caller owns independent HTTP exchange/reference evidence and must refuse
    retries, fallback, wrong endpoint and cross-call substitutions separately.
    """
    if type(status) is not int or status != 200:
        raise ValueError('instance-info fallback is not qualifier evidence')
    data = json.loads(raw.decode('utf-8'), object_pairs_hook=_unique)
    if (type(data) is not dict or 'data' in data or 'error' in data or
            {'transport', 'url', 'discovery', 'connected', 'program_count',
             'open_programs', 'open_programs_truncated'}.intersection(data) or
            type(data.get('pid')) is not int or data['pid'] != pid or
            data.get('project') != project or data.get('project_path') != locator or
            data.get('server_kind') != 'gui' or data.get('tcp_port') != 8089):
        raise ValueError('not the retained GUI instance-info')
    programs = data.get('programs')
    # The qualifier fixture deliberately has one program. Refuse larger rosters
    # rather than reproducing the general truncation or fallback paths.
    if type(programs) is not list or len(programs) != 1:
        raise ValueError('not the tiny qualifier project roster')
    entry = programs[0]
    if (type(entry) is not dict or type(entry.get('open')) is not bool or
            type(entry.get('path')) is not str or not entry['path'].startswith('/')):
        raise ValueError('invalid qualifier project roster')
    # PIN_URL plus project transport binding provides this initial insertion
    # order; updating project keeps its original position in Python's dict.
    info = dict(transport='tcp', url=URL, discovery='active-tcp', project=project)
    info.update(data)
    del info['programs']
    info.update(connected=True, program_count=1,
                open_programs=[entry['path']] if entry['open'] else [])
    return json.dumps({'instances': [info]}, indent=2).encode('utf-8')
