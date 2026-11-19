"""Marker-only installed-client callback; no startup, recovery, or native effects."""
import asyncio
import json
import re
from pathlib import Path

from combined_installed_sdk import SELECTED, marker, put, require, wrong_selector
from runtime_replies import application
from trace_replies import _unique, require_traces


NO_TRACE = "No active debug trace. Attach to a process first via the Debugger's connection panel or debugger_launch."


def require_memory(result, address, nonce, active):
    require(len(result.content) == 1 and result.content[0].type == 'text', 'wrong memory reply shape')
    text = result.content[0].text
    if not active and result.isError:
        require(text == 'Error executing tool debugger_read_memory: ' + NO_TRACE,
                'not the absent-current refusal')
        return
    body = json.loads(text, object_pairs_hook=_unique)
    require(active and type(body) is dict and not result.isError and not body.get('error')
            and body.get('address') == address and type(body.get('size')) is int
            and body['size'] == 16 and body.get('hex') == nonce,
            'wrong retained marker or current coordinates')


async def qualify_marker(d, descriptor, jvm, gates, run_installed_bridge, observe_installed, exact_live_catalog):
    """Only for the fresh, authorized marker allocation and exact reviewed inputs."""
    async def ready(name):
        async with asyncio.timeout(90):
            while True:
                require(jvm.poll() is None and not (gates / 'scenario.abort').exists(), 'marker owner unavailable')
                if (gates / (name + '.ready')).is_file():
                    return
                await asyncio.sleep(.05)

    def advance(stage):
        (gates / (stage + '.go')).touch(exist_ok=False)

    def route(phase):
        return json.loads((gates / ('ROUTE_MARKER_' + phase.upper() + '.receipt')).read_bytes(), object_pairs_hook=_unique)

    try:
        await ready('marker_attach')
        anchor = route('attach')
        nonce = anchor['nonce']
        locator = str(Path(d['paths']['project']) / 'combined')
        require((anchor['pid'], anchor['locator'], anchor['url'], anchor['runningTools'], anchor['openTraces'], anchor['traceActive']) ==
                (jvm.pid, locator, d['environment']['GHIDRA_MCP_URL'], ['Debugger'], 0, False)
                and bool(anchor['start']) and re.fullmatch('[a-f0-9]{32}', nonce), 'wrong marker route')

        async def operation(client, observe):
            put(gates, 'MARKER_INITIALIZE', (await client.initialize()).model_dump(mode='json'))
            actual = observe()
            put(gates, 'ACTIVE_CLIENT', dict(actual, nonce=nonce))

            async def raw(tag, tool, args):
                result = await client.call_tool(tool, args)
                put(gates, tag, {'tool': tool, 'args': args, 'result': result.model_dump(mode='json')})
                return result

            application(await raw('MARKER_GROUP', 'load_tool_group', {'group': 'all'}))
            tools = await client.list_tools()
            exact_live_catalog(tools, Path(d['catalog']['path']), d['catalog']['sha256'])
            put(gates, 'MARKER_CATALOG', tools.model_dump(mode='json'))
            require_traces(await raw('MARKER_ATTACH_ROSTER', 'debugger_traces', {}))
            advance('marker_attach')
            for phase, count, active in [('inactive', 1, False), ('active', 1, True), ('closed', 0, False)]:
                stage = 'marker_' + phase
                await ready(stage)
                require(route(phase) == dict(anchor, openTraces=count, traceActive=active) and observe() == actual,
                        'marker JVM route or SDK changed')
                bound = (gates / 'ACTIVE_CLIENT_BOUND.receipt').read_text()
                require(bound == f"{actual['pid']}:{actual['start_ticks']}", 'wrong installed client binding')
                roster = await raw(stage + '_roster', 'debugger_traces', {})
                name = 'owned-' + nonce
                if active:
                    require(not roster.isError and len(roster.content) == 1 and roster.content[0].type == 'text', 'wrong roster shape')
                    rows = json.loads(roster.content[0].text, object_pairs_hook=_unique)
                    require(type(rows) is list and len(rows) == 1 and type(rows[0]) is dict
                            and set(rows[0]) == {'name', 'current', 'module_count', 'thread_count'}
                            and rows[0]['name'] == name and rows[0]['current'] is True
                            and all(type(rows[0][key]) is int and rows[0][key] == 0 for key in ('module_count', 'thread_count')),
                            'wrong current marker roster')
                else:
                    require_traces(roster, marker=name if count else None)
                address = (gates / 'MARKER_ADDRESS.receipt').read_text()
                require_memory(await raw(stage + '_memory', 'debugger_read_memory', {'address': address, 'size': 16}),
                               address, nonce, active)
                if active:
                    marker(application(await raw(stage + '_program', 'get_comment', SELECTED)), 'Owned seed ' + nonce)
                    missing = '/absent-' + nonce + '.com'
                    wrong_selector(await raw(stage + '_wrong_program', 'get_comment', dict(SELECTED, program=missing)), missing)
                require(observe() == actual, 'installed client identity changed')
                advance(stage)
            return actual

        with (gates / 'marker-client.stderr').open('xb') as err:
            actual, reap = await run_installed_bridge(d, descriptor, operation, err, installed_launcher=True,
                                                     observe=lambda pid, cmd: observe_installed(d, pid, cmd))
        require(actual['pid'] == reap['pid'], 'wrong client wait identity')
        await ready('marker_client_closed')
        put(gates, 'ACTIVE_CLIENT_REAP', dict(reap, nonce=nonce, start_ticks=actual['start_ticks']))
        advance('marker_client_closed')
    except BaseException:
        (gates / 'scenario.abort').touch(exist_ok=True)
        raise
