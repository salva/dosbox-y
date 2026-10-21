local rcp=dofile('/work/dosbox-y/lua-debugger/rcp_dispatcher.lua')
assert(dbg.status().stopped)
local found=false
for i=1,2000 do
 local r=dbg.regs()
 local b=dbg.mem_read({seg=r.cs,off=r.ip},4)
 if b:byte(1)==0xfe and b:byte(2)==0x38 then
  dbg.log(string.format('F01_BEFORE cs=%04x ip=%04x cb=%d',r.cs,r.ip,b:byte(3)+256*b:byte(4)))
  local ok,e=pcall(dbg.step,1)
  local a=dbg.regs()
  dbg.log(string.format('F01_CALLBACK ok=%s event=%s cs=%04x ip=%04x',tostring(ok),type(e)=='table' and tostring(e.type) or tostring(e),a.cs,a.ip))
  local again,v=pcall(dbg.step,1)
  local z=dbg.regs()
  dbg.log(string.format('F01_CONTINUE ok=%s event=%s cs=%04x ip=%04x',tostring(again),type(v)=='table' and tostring(v.type) or tostring(v),z.cs,z.ip))
  found=true;break
 end
 dbg.step(1)
end
assert(found,'callback not reached')
dbg.log('F01_RED_PROBE_DONE')
