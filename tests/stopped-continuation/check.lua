-- Actual standalone stopped Lua + in-emulator RCP adapter, no guest writes.
local rcp=dofile('lua-debugger/rcp_dispatcher.lua')
assert(dbg.status().stopped)
local found=false
for i=1,2000 do
 local r=dbg.regs()
 local b=dbg.mem_read({seg=r.cs,off=r.ip},4)
 if b:byte(1)==0xfe and b:byte(2)==0x38 then
  local method=os.getenv('F01_METHOD') or 'step'
  local function cross()
   if method=='step' then return dbg.step(10) end
   return dbg.run_until_event({instruction_limit=10})
  end
  local ok,e=pcall(cross)
  assert(ok and e.type=='error' and e.message:find('dispose session',1,true))
  local after=dbg.regs()
  assert(after.cs==r.cs and after.ip==r.ip+4)
  for _,fn in ipairs({function() return dbg.step(1) end,
                     function() return dbg.run_until_event({instruction_limit=10}) end}) do
   local good,denied=pcall(fn)
   assert(good and denied.type=='error' and denied.message:find('dispose session',1,true))
   local now=dbg.regs();assert(now.cs==after.cs and now.ip==after.ip)
  end
  local line=rcp.process_line('{"rcp":"0.1","id":"denied","cmd":"step","args":{"count":1}}')
  assert(line:find('"type":"error"',1,true) and line:find('dispose session',1,true))
  io.stdout:write('F01_RCP_DENIAL '..line..'\n');io.stdout:flush()
  dbg.log('F01_ACTUAL_LUA_'..method..'_ERROR_AND_CONTINUATION_DENIAL_PASS')
  found=true;break
 end
 local e=dbg.step(1);assert(e.type=='step')
end
assert(found,'callback not reached')
