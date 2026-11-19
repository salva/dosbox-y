-- Exercise the actual patched host with the pinned final-wait transport model.
-- Intercept only the optional sink; never create the guest path or open FD3.
local file = assert(io.open(assert(arg[1]), 'rb'))
local model = file:read('a'); assert(file:close())
local path = '/tmp/guarded-combined/receipts/native-load'
local line = ('dosbox-com-load-v1 123 42 7 2048 2048 256 33024 5\n')
local opened, written, closed, removed = 0, 0, 0, 0
local mode = 'absent'
local function install()
 local f = package.loaded['posix.fcntl']
 f.O_WRONLY, f.O_CREAT, f.O_EXCL = 1, 64, 128
 f.open = function(p, flags, perm)
  opened=opened+1
  assert(p==path and flags==193 and perm==384)
  assert(package.loaded.host.last_observation.com.identity==7)
  if mode=='exists' then return nil end
  return 12
 end
 local u=package.loaded['posix.unistd']
 u.getpid=function() return 123 end
 u.write=function(fd, bytes)
  written=written+1;assert(fd==12 and bytes==line)
  return mode=='short' and #bytes-1 or #bytes
 end
 local close=u.close
 u.close=function(fd) if fd==12 then closed=closed+1;return 0 end return close(fd) end
 u.unlink=function(p) removed=removed+1;assert(p==path);return 0 end
 package.loaded.safe_read={read=function(_,_,_,_,done) done({}) end}
end
local function replace(from,to)
 local i,j=model:find(from,1,true);assert(i and not model:find(from,j+1,true))
 model=model:sub(1,i-1)..to..model:sub(j+1)
end
replace("host=require('host')", "install();host=require('host')")
replace("local ok,e=host.run{descriptor=", [[
local mode = modes[_] or 'absent'
setmode(mode)
local before=counts()
local valid=mode~='not-com'
o.ordinary_real=valid;o.com={valid=valid,identity=7,psp=2048,entry_cs=2048,entry_ip=256,start=33024,length=5}
o.segments={{},{base=32768},{base=32768}}
local ok,e=host.run{qualification_initial_com_receipt=mode~='absent',descriptor=]])
replace('assert(ok,e);assert(s.waits==2 and s.finished)', [[assert(ok,e);assert(s.waits==2 and s.finished)
check(mode,before)]])
local function counts() return {opened,written,closed,removed} end
local function check(kind,before)
 local expected=({normal={1,1,1,0},exists={1,0,0,0},short={1,1,1,1}})[kind] or {0,0,0,0}
 for i,n in ipairs(counts()) do assert(n-before[i]==expected[i],kind..' sink operation '..i) end
end
assert(load(model,'@owner-receipt-model','t',setmetatable({install=install,counts=counts,check=check,
 setmode=function(v) mode=v end,modes={'absent','normal','exists','short','not-com'}},{__index=_G})))()
print('PASS initial receipt opt-in, exact column values, no refresh receipt, collision and short-write isolation')
