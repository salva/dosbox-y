import asyncio,json,os,pathlib
from mcp import ClientSession,StdioServerParameters
from mcp.client.stdio import stdio_client
s=pathlib.Path(os.environ['INTAKE']); e=pathlib.Path((s/'external-root.txt').read_text().strip())
async def main():
 env=dict(os.environ,GHIDRA_MCP_URL='http://127.0.0.1:18979',GHIDRA_MCP_REQUIRE_PROGRAM_SELECTORS='1',GHIDRA_DEBUGGER_TOOLS='0',GHIDRA_MCP_ALLOW_SCRIPTS='0',GHIDRA_MCP_FILE_ROOT=str(e/'files'),XDG_RUNTIME_DIR=str(e/'run'))
 events=[]
 async def message(m):
  events.append(str(m))
 async with stdio_client(StdioServerParameters(command=str(e/'installed/bin/bridge-mcp-ghidra'),args=['--project','intake'],env=env,cwd=str(e))) as (r,w):
  async with ClientSession(r,w,message_handler=message) as c:
   (s/'initialize.json').write_text((await c.initialize()).model_dump_json(indent=2))
   (s/'catalog-lazy.json').write_text((await c.list_tools()).model_dump_json(indent=2))
   for name,args in [('list_instances',{}),('connect_instance',{'project':'intake'}),('list_tool_groups',{}),('load_tool_group',{'group':'all'})]:
    result=await c.call_tool(name,args); (s/(name+'.json')).write_text(result.model_dump_json(indent=2))
   tools=await c.list_tools(); (s/'catalog-full.json').write_text(tools.model_dump_json(indent=2))
   outside=e/'outside-root-tiny.c'
   outside.write_text('int main(void) { return 42; }\n')
   for idx,(name,args) in enumerate([('list_project_files',{'folder':'/'}),('get_metadata',{}),('get_metadata',{'program':'/tiny'}),('run_script_inline',{'code':'// disabled refusal probe','program':'/tiny'}),('import_file',{'file_path':str(outside),'auto_analyze':False})]):
    result=await c.call_tool(name,args); (s/(str(idx)+'-refusal-'+name+'.json')).write_text(result.model_dump_json(indent=2))
   assert len(tools.tools) == 207
   for idx in range(5):
    result=json.loads(next(s.glob(str(idx)+'-refusal-*.json')).read_text())
    assert result['isError'] == (idx in (1,3,4)), result
   print('TOOLS',len(tools.tools)); print([t.name for t in tools.tools])
 (s/'notifications.json').write_text(json.dumps(events,indent=2))
asyncio.run(main())
