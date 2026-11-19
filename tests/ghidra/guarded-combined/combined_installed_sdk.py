"""Inert SDK callback for the combined witness. No CLI or process startup.

The admitted supervisor must supply the original installed console runner,
verified process observer, exact frozen catalog checker and owned JVM.
"""
import asyncio
import json
import os
from pathlib import Path
import time

from combined_roster_gates import CombinedRosterGates
from trace_replies import _unique
from runtime_replies import application


PROGRAM = '/routing.com'
ADDRESS = '0000:0000'
SELECTED = {'program': PROGRAM, 'address': ADDRESS}


def require(condition, message):
    if not condition:
        raise ValueError(message + '; no replay')


def marker(body, expected):
    require(body.get('address') == ADDRESS and body.get('plate') == expected
            and body.get('comment') == expected and body.get('has_comment') is True
            and all(k in body and body[k] is None for k in ('pre', 'eol', 'post', 'repeatable')),
            'exact plate comment not retained')


def wrong_selector(result, selector):
    require(len(result.content) == 1 and result.content[0].type == 'text', 'not a single refusal')
    text = result.content[0].text
    try:
        body = json.loads(text, object_pairs_hook=_unique)
    except json.JSONDecodeError:
        require(result.isError, 'non-error refusal text')
        message = text
    else:
        message = body.get('error') if type(body) is dict else None
    require(type(message) is str and 'Program not found: ' + selector in message, 'wrong named selector refusal')


async def static_during(call, raw, nonce):
    seed, written = 'Owned seed ' + nonce, 'Owned write ' + nonce
    marker(await call('DURING-seed', 'get_comment', SELECTED), seed)
    selector = '/absent-' + nonce + '.com'
    wrong_selector(await raw('DURING-refusal', 'get_comment', dict(SELECTED, program=selector)), selector)
    code = await call('DURING-disassembly', 'disassemble_bytes', {
        'program': PROGRAM, 'start_address': ADDRESS, 'length': 5, 'include_instructions': True,
        'max_instructions': 2, 'restrict_to_execute_memory': False, 'dry_run': False})
    instructions = code.get('instructions', [])
    require(code.get('instructions_total') == 2 and [(i['mnemonic'].upper(), i['length'], i['bytes']) for i in instructions]
            == [('MOV', 3, 'b83412'), ('JMP', 2, 'ebfe')], 'wrong owned disassembly')
    fn = await call('DURING-function', 'create_function', dict(SELECTED, name='owned_entry', dry_run=False))
    require(fn.get('success') is True and fn.get('function_name') == 'owned_entry' and fn.get('body_size', 0) > 0,
            'owned function not created')
    analysis = await call('DURING-analysis', 'run_analysis', {'program': PROGRAM})
    require(analysis.get('success') is True and analysis.get('program') == 'routing.com'
            and type(analysis.get('total_functions')) is int and analysis['total_functions'] > 0,
            'owned analysis not completed')
    pair = {'program': PROGRAM, 'struct_name': 'OwnedPair'}
    made = await call('DURING-create-struct', 'create_struct', {'program': PROGRAM, 'name': pair['struct_name'],
        'fields': '[{"name":"value","type":"byte","offset":0},{"name":"flag","type":"byte","offset":1}]',
        'dry_run': False})
    require(made.get('name') == pair['struct_name'] and made.get('field_count') == 2 and made.get('size') == 2,
            'owned structure not created')

    def layout(body):
        require(body.get('name') == pair['struct_name'] and body.get('size') == 2
                and [(f['name'], f['offset'], f['size'], f['type']) for f in body.get('fields', [])]
                == [('value', 0, 1, 'byte'), ('flag', 1, 1, 'byte')], 'wrong exact structure layout')

    layout(await call('DURING-layout', 'get_struct_layout', pair))
    edit = await call('DURING-edit', 'set_comment', dict(SELECTED, comment=written, type='plate', dry_run=False))
    require(edit.get('status') == 'success', 'owned plate edit not reported')
    marker(await call('DURING-edit-readback', 'get_comment', SELECTED), written)
    saved = await call('DURING-save', 'save_program', {'program': PROGRAM})
    require(saved.get('success') is True and saved.get('saved') is True, 'no positive owned save')
    closed = await call('DURING-close', 'close_program', {'name': PROGRAM, 'save': True, 'dry_run': False})
    require(closed.get('success') is True and closed.get('name') == PROGRAM
            and type(closed.get('closed_count')) is int and closed['closed_count'] > 0, 'no positive owned close')
    opened = await call('DURING-open', 'open_program', {'path': PROGRAM, 'auto_analyze': False, 'dry_run': False})
    require(opened.get('success') is True and opened.get('path') == PROGRAM and opened.get('read_only') is False
            and opened.get('auto_analyzed') is False and opened.get('function_count', 0) > 0, 'no matching writable reopen')
    marker(await call('DURING-reopened-plate', 'get_comment', SELECTED), written)
    layout(await call('DURING-reopened-layout', 'get_struct_layout', pair))


def put(gates, tag, value):
    path = gates / (tag + '.pending')
    with path.open('x') as stream:
        json.dump({'monotonic_ns': time.monotonic_ns(), 'value': value}, stream, allow_nan=False)
    os.link(path, gates / (tag + '.json'), follow_symlinks=False)
    path.unlink()


async def qualify(d, descriptor, jvm, gates, run_installed_bridge, observe_installed, exact_live_catalog, release_before, release_during):
    try:
        await _qualify(d, descriptor, jvm, gates, run_installed_bridge, observe_installed, exact_live_catalog, release_before, release_during)
    except BaseException:
        # This is a refusal, not proof that the in-flight SDK call did not act.
        (gates / 'scenario.abort').touch(exist_ok=True)
        raise


async def _qualify(d, descriptor, jvm, gates, run_installed_bridge, observe_installed, exact_live_catalog, release_before, release_during):
    async def await_file(name):
        path = gates / name
        async with asyncio.timeout(90):
            while True:
                require(jvm.poll() is None and not os.path.lexists(gates / 'scenario.abort'),
                        'JVM unavailable before ' + name)
                if path.is_file():
                    return path
                await asyncio.sleep(.05)

    await await_file('attach.ready')
    attach = json.loads((gates / 'ROUTE_ATTACH.receipt').read_bytes(), object_pairs_hook=_unique)
    locator = str(Path(d['paths']['project']) / 'combined')
    require((attach['pid'], attach['locator'], attach['url'], attach['address']) ==
            (jvm.pid, locator, d['environment']['GHIDRA_MCP_URL'], ADDRESS) and bool(attach['start']), 'wrong JVM route')
    nonce = attach['nonce']
    require(callable(release_before) and callable(release_during), 'protected releases required')
    roster = CombinedRosterGates(gates, nonce, release_before)

    async def operation(client, observe):
        put(gates, 'INITIALIZE', (await client.initialize()).model_dump(mode='json'))
        actual = observe()
        put(gates, 'ACTIVE_CLIENT', dict(actual, nonce=nonce))
        (gates / 'attach.go').touch(exist_ok=False)

        async def raw(tag, tool, args):
            result = await client.call_tool(tool, args)
            put(gates, tag, {'tool': tool, 'args': args, 'result': result.model_dump(mode='json')})
            return result

        async def call(tag, tool, args):
            return application(await raw(tag, tool, args))

        await call('GROUP', 'load_tool_group', {'group': 'all'})
        discovered = await client.list_tools()
        expected = d['catalog']
        exact_live_catalog(discovered, Path(expected['path']), expected['sha256'])
        put(gates, 'LIVE_CATALOG', discovered.model_dump(mode='json'))

        async def phase_callback(phase, result):
            put(gates, phase + '-roster', result.model_dump(mode='json'))
            anchor = json.loads((gates / ('ROUTE_' + phase + '.receipt')).read_bytes(), object_pairs_hook=_unique)
            expected_route = dict(attach, openTraces={'PRE_MARKER': 0, 'BEFORE': 1, 'DURING': 2, 'AFTER': 1, 'POST_MARKER': 0}[phase],
                                  traceActive=phase == 'DURING')
            require(anchor == expected_route and observe() == actual, 'retained route or SDK identity changed')
            instances = await call(phase + '-instance', 'list_instances', {})
            project = await call(phase + '-project', 'get_project_info', {})
            items = instances['instances']
            require(len(items) == 1 and items[0].get('connected') is True and
                    (items[0].get('pid'), items[0].get('project_path'), items[0].get('url')) ==
                    (jvm.pid, locator, attach['url']), 'wrong sole installed instance')
            require(project.get('has_project') is True and project.get('project_name') == 'combined'
                    and project.get('running_tools') == ['Debugger'], 'wrong explicit project and inner tool')
            data = await call(phase + '-bytes', 'read_memory', dict(SELECTED, length=5))
            require(data.get('length') == 5 and data.get('hex') == 'b83412ebfe', 'wrong owned program bytes')
            if phase == 'DURING':
                await static_during(call, raw, nonce)
            else:
                prefix = 'Owned seed ' if phase in ('PRE_MARKER', 'BEFORE') else 'Owned write '
                marker(await call(phase + '-plate', 'get_comment', SELECTED), prefix + nonce)
            if phase == 'BEFORE':
                require(observe() == actual, 'SDK owner changed before launch release')

        async with asyncio.timeout(140):
            for phase in roster.phases:
                await await_file(phase + '.ready')
                await roster.qualify(phase, client, phase_callback)
                if phase == 'DURING':
                    release_during(nonce, observe, actual)
            require(observe() == actual, 'final SDK process changed')
        return actual

    with (gates / 'active-client.stderr').open('xb') as err:
        actual, reap = await run_installed_bridge(d, descriptor, operation, err, installed_launcher=True,
                                                 observe=lambda pid, cmd: observe_installed(d, pid, cmd))
    require(actual['pid'] == reap['pid'], 'wait did not bind installed client')
    await await_file('client_closed.ready')
    put(gates, 'ACTIVE_CLIENT_REAP', dict(reap, nonce=nonce, start_ticks=actual['start_ticks']))
    (gates / 'client_closed.go').touch(exist_ok=False)
