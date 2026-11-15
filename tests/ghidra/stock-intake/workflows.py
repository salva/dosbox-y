"""Record selected stock MCP calls; exit zero is transport, not semantic success.

WORKFLOW_ROOT holds external-root.txt and plan.json. Never replay mutations to
obtain green: use new owned inputs and receipt directories, review raw results.
"""
import asyncio
import json
import os
from pathlib import Path
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def main():
    root = Path(os.environ['WORKFLOW_ROOT'])
    external = Path((root / 'external-root.txt').read_text().strip())
    plan = json.loads((root / 'plan.json').read_text())
    if (root / 'calls.json').exists():
        raise SystemExit('Existing receipts: refuse overwrite and automatic replay')
    env = dict(os.environ,
        GHIDRA_MCP_URL=os.environ.get('WORKFLOW_URL', 'http://127.0.0.1:18981'),
        GHIDRA_MCP_REQUIRE_PROGRAM_SELECTORS='1', GHIDRA_DEBUGGER_TOOLS='0',
        GHIDRA_MCP_ALLOW_SCRIPTS='0', GHIDRA_MCP_FILE_ROOT=str(external / 'files'),
        XDG_RUNTIME_DIR=str(external / os.environ.get('WORKFLOW_RUNTIME', 'run')))
    project = os.environ.get('WORKFLOW_PROJECT', 'intake')
    params = StdioServerParameters(command=os.environ['WORKFLOW_BRIDGE'],
        args=['--project', project] if project else [], env=env, cwd=str(external))
    receipts = []
    async with stdio_client(params) as (reader, writer):
        async with ClientSession(reader, writer) as client:
            (root / 'initialize.json').write_text(
                (await client.initialize()).model_dump_json(indent=2))

            async def call(name, arguments):
                result = await client.call_tool(name, arguments)
                receipts.append(dict(name=name, arguments=arguments, result=result.model_dump()))
                (root / 'calls.json').write_text(json.dumps(receipts, indent=2))
                print(name, 'ERROR' if result.isError else 'OK', flush=True)

            await call('load_tool_group', {'group': 'all'})
            (root / 'catalog.json').write_text(
                (await client.list_tools()).model_dump_json(indent=2))
            for entry in plan:
                await call(entry['name'], entry['arguments'])


if __name__ == '__main__':
    asyncio.run(main())
