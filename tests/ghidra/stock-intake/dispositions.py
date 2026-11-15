"""Render exhaustive live catalog dispositions from retained qualification receipts.

No call is dispatched. `invoked` is not `verified`. Schemas remain in the input
catalogs; raw call indices preserve every failure including superseded bad inputs.
"""
import argparse
import json
from pathlib import Path

PHASES = ['.', 'phase2', 'phase3', 'phase4', 'phase5', 'phase6', 'phase7', 'tcp', 'final-readback']
# Manually reviewed representative semantic results, not blanket isError inference.
VERIFIED = set('list_instances list_project_files list_open_programs get_project_info open_program get_metadata get_entry_points get_address_spaces read_memory disassemble_bytes create_function find_functions get_functions force_decompile get_function_pcode get_xrefs_to get_xrefs_from get_function_call_graph list_strings list_program_items search_byte_patterns set_comment create_label set_bookmark create_enum get_enum_values create_struct get_struct_layout apply_data_type create_memory_block set_function_prototype analyze_dataflow batch_set_comments get_comment list_bookmarks save_program close_program import_file run_analysis analysis_status diff_functions add_memory_reference rename_function search_tools emulate_function server_status load_tool_group'.split())
DURABLE = set('set_comment set_bookmark create_enum create_struct apply_data_type create_memory_block set_function_prototype batch_set_comments rename_function'.split())


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('receipts', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    catalogs = {mode: json.loads((args.receipts / path).read_text())['tools']
                for mode, path in [('headless', 'catalog.json'),
                                   ('gui', 'gui-catalog/catalog.json')]}
    calls = {}
    for phase in PHASES + ['gui-catalog']:
        path = args.receipts / phase / 'calls.json'
        for index, call in enumerate(json.loads(path.read_text())):
            calls.setdefault((('gui' if phase == 'gui-catalog' else 'headless'), call['name']), []).append(
                (f'{phase}/calls.json#{index}', call['result'].get('isError', False)))
    lines = ['# Stock live tool dispositions', '',
             'Generated from exact live catalogs and call receipts. `V` is reviewed bounded',
             'semantic evidence, `P` is save/release/reopen evidence; neither means general',
             'correctness. A failed request remains in the error column after later success.',
             'Advertised/discoverable counts: headless 207; GUI 222. Every row is advertised',
             'and discoverable after load_tool_group(all). Invocability of uncalled tools',
             'is unknown. GUI TraceRMI semantics are delegated, not executed here.', '',
             '| Scope | Tool | Invoked | V | P | Errors retained | Disposition / raw calls |',
             '|---|---|---|---|---|---|---|']
    for mode, tools in catalogs.items():
        assert len({t['name'] for t in tools}) == len(tools)
        for tool in sorted(tools, key=lambda t: t['name']):
            name = tool['name']
            entries = calls.get((mode, name), [])
            verified = name in VERIFIED and mode == 'headless' or mode == 'gui' and name in {'load_tool_group', 'list_instances'}
            durable = mode == 'headless' and name in DURABLE
            disposition = 'verified-bounded' if verified else 'invoked-unverified' if entries else 'untested'
            if name.startswith('debugger_'):
                disposition = 'untested; GUI TraceRMI delegated; external proxy OFF is not backend disable'
            if name.startswith('run_script'):
                disposition = 'policy-disabled' + ('; refusal observed' if entries else '; untested refusal')
            if name == 'configure_analyzer':
                disposition = 'failed: listed ASCII Strings refused as not found; no setting change proved' if entries else 'untested'
            if name == 'server_repositories' and entries:
                disposition = 'backend-unsupported in disconnected local session; refusal observed, auth untested'
            if name == 'emulate_function' and entries:
                disposition += '; 16-bit FAILED fixed stack outside address space; 32-bit deterministic only'
            refs = ', '.join(ref + (' ERROR' if error else '') for ref, error in entries)
            lines.append(f'| {mode} | `{name}` | {bool(entries)} | {verified} | {durable} | {sum(error for _,error in entries)} | {disposition}; {refs or "no invocation"} |')
    args.output.write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
