-- SPDX-License-Identifier: GPL-2.0-or-later
-- Execute the complete pinned Lua launcher/host/lifecycle with the actual
-- managed wire and codec. Deterministic doubles at OS and Trace RMI boundaries.
local base, overlay = assert(arg[1]), assert(arg[2])
package.path = base..'/?.lua;'..base..'/?/init.lua'
package.cpath = ''
local protocol = require('dosbox.managed_protocol')
local limits = {input_bytes=4096,values_bytes=4096,diagnostic_bytes=256,
 max_depth=16,worker_bytes=4096,response_bytes=4096,output_bytes=8192}
local function run(dir, opt, case)
 local step_case=case:match('^step%-')~=nil
 local events, got, lines = {}, {}, {}
 local function event(s) events[#events+1]=s end
 local clock, close_at, kill_at, stopped, armed, stop_at = 0, nil, nil, false, false, nil
 local inbox, answer, trace, eof = {}, nil, nil, false
 local function response(v,status,value,generation)
  answer=protocol.encode(protocol.record('response',1,generation or v.generation,
   {request_type=v.type,status=status,value=value}),limits)
 end
 local function reap()
  if case=='wait-error' and stopped then return nil, 'test wait error' end
  if case=='signal-reap' and kill_at then return true,23,'signal',9 end
  if case=='term-reap' and close_at then return true,23,'exit',0 end
  if (case=='pending' and close_at) or (case~='signal-reap' and case~='term-reap'
      and case~='kill-deadline' and case~='wait-error' and stopped and clock>=(stop_at or clock)+100) then
   return true,case=='wrong-pid' and 24 or 23,'exit',0
  end
  return false
 end
 local child={fds=function() return 23,12 end,
  arm=function() armed=true; return true,true end,
  reap=function()
   local ok,p,k,v=reap();event(ok and ('reap:'..p..':'..k..':'..v) or ok==nil and 'wait-error' or 'no-reap')
   return ok,p,k,v
  end,
  signal=function(_,sig)
   event('signal:'..sig)
   if sig==15 then close_at=clock else kill_at=clock end
   return not (case=='kill-deadline' and sig==9), 'test signal result'
  end,
  close_io=function() event('child-close-io') end}
 local u={read=function(fd,n)
   assert(fd==0 and n==1 and not stopped);event('stdin-read');stopped=true;stop_at=clock
   return case=='byte' and 'x' or ''
  end, close=function(fd)
   assert(fd==11);event('trace-close')
   if case=='trace-close-error' then return nil,'test close error' end
   return 0
  end}
 local modules={
  ['teardown_sink']=function(path,q,report)
   assert(path=='/tmp/guarded-combined/receipts/teardown.sock' and not got.sink)
   assert(events[#events]=='trace-close');got.sink=q;assert(report==got.result[3])
   if case=='step-sink-loss' then error('synthetic lost sink') end
  end,
  ['posix.unistd']=u,
  ['posix.fcntl']={F_GETFL=1,F_SETFL=2,O_NONBLOCK=4,fcntl=function() return 0 end},
  ['posix.errno']={EINTR=1,EAGAIN=2,EINPROGRESS=3},
  ['posix.signal']={SIGPIPE=1,SIG_IGN=1,signal=function() return true end},
  ['posix.poll']={poll=function(fds,timeout)
   if fds[0] then
    assert(timeout==0)
    if not stopped and (case=='no-owner' or got.ready and (not step_case or got.step_end) and case~='pending' and case~='reverse'
        or case=='pending' and got.registers and not answer) then
     fds[0].revents=case=='byte' and {IN=true} or {HUP=true}
     return 1
    end
    return 0
   end
   assert(timeout>=0 and timeout<=20 and #events<2500,'unexpected loop or deadline')
   event(('poll:%d:%s:%s'):format(timeout,tostring(fds[11]~=nil),tostring(fds[12]~=nil)))
   clock=clock+math.max(1,timeout)
   if fds[11] and fds[11].events.IN and trace.pending then fds[11].revents={IN=true} end
   if fds[12] then
    fds[12].revents={OUT=fds[12].events.OUT,
     IN=fds[12].events.IN and (#inbox>0 or answer~=nil or eof)}
   end
   return 1
  end},
  ['posix.sys.socket']={AF_INET=1,SOCK_STREAM=1,socket=function() return 11 end,
   connect=function(fd) assert(fd==11);return true end,
   send=function(fd,bytes)
    assert(fd==12)
    local v=assert(protocol.decode(bytes:sub(1,-2),limits));event('send:'..v.type)
    if v.type=='registers' then
     got.registers=true
     if case~='pending' then
      local regs={code_big=false}
      for k in ('ax bx cx dx cs ds es ss fs gs ip eip flags eax ebx ecx edx esi edi ebp esp'):gmatch('%S+') do regs[k]=0 end
      response(v,'ok',regs)
     end
    elseif v.type=='start_step' and step_case then
     response(v,'ok',true)
    elseif v.type=='wait' and step_case then
     response(v,'ok',{state='stopped',reason='step'})
    elseif v.type=='observation' then
     got.observations=(got.observations or 0)+1
     local segments={};for i=1,6 do segments[i]={selector=0,base=0,limit=0,expand_down=false} end
     response(v,'ok',{ordinary_real=step_case,protected_mode=not step_case,virtual_8086=false,code_big=false,
      stack_big=false,read_cap=1,invocation=1,checkpoint=1,ram={},breakpoints={},segments=segments,
      com={valid=step_case,identity=step_case and ((case=='step-other-load' and got.observations>1) and 8 or 7) or 0,psp=0,entry_cs=0,entry_ip=0,start=0,length=step_case and 1 or 0},
      mz={valid=false,identity=0,psp=0,entry_cs=0,entry_ip=0,start=0,length=0,load_segment=0,
       relocation_segment=0,relocations={}}})
    else
     assert(v.type=='close' and v.generation==(step_case and 7 or 3))
     if case=='refused' then response(v,'error',{code='binding_error',message='fixture refusal'})
     elseif case=='mismatch' then response(v,'ok',true,v.generation+1)
     elseif case=='unreceived' then eof=true
     elseif case~='silent' then response(v,'ok',true) end
    end
    return #bytes
   end,
   recv=function(fd,n)
    if fd==11 then return 'trace-fixture' end
    assert(fd==12 and armed)
    local bytes=table.remove(inbox,1) or answer
    if bytes then
     if bytes==answer then
      answer=nil
      if case=='peer-eof' and stopped then eof=true end
     end
     assert(#bytes<=n);return bytes
    end
    assert(eof);eof=false;event('managed-eof');return ''
   end},
  child_lifecycle={now_ms=function() return clock end,spawn=function()
   event('spawn');inbox[1]=protocol.encode(protocol.record('ready',1,0,{limits=limits,read_cap=1}),limits)
   return child
  end},
  trace_wire={load=function() end,new=function()
   trace={reverse={},send_slice=function() return '' end,want=function() return 64 end,
    request=function(t,kind,_,_,cb) assert(not t.pending);t.pending={request=kind,cb=cb} end,
    reply=function(t)
     local name=assert(table.remove(t.reverse,1));event('reverse-reply')
     if name=='terminate' then stopped=true;stop_at=clock end
    end,
    feed=function(t)
     local p=assert(t.pending);t.pending=nil
     if case=='step-conflict' and p.request=='request_end_tx' and got.observations==2 then
      t.reverse[1]='step_into'
     end
     p.cb({})
     if step_case and p.request=='request_activate' and not got.step_offer then
      got.step_offer=true;t.reverse[1]='step_into'
     elseif step_case and p.request=='request_end_tx' and got.observations==2 then
      got.step_end=true
     end
     if case=='reverse' and got.ready then t.reverse[1]='terminate' end
    end}
   return trace
  end},
  actions={methods=function() return {} end, validate=function(req) return req,{},true end},
  projection=(function()
   local p={snap=0,tx=0}
   local function tx()
    p.tx=p.tx+1
    return {{'request_end_tx','reply_end_tx',{txid={id=p.tx}}}}
   end
   p.stopped=function(_,_,initial)
    if step_case then
     if not initial then p.snap=p.snap+1 end
     local q=tx()
     if initial then q[#q+1]={'request_activate','reply_activate',{}} end
     return q
    end
    return {{'request_fixture','reply_fixture',{}}}
   end
   p.execution=function() p.snap=p.snap+1;return tx() end
   return p
  end)(),
  safe_read={read=function(_,_,_,_,cb) cb({}) end},launch_config={argv=function() return {'unused'} end},
 }
 local out={write=function(_,s)
   lines[#lines+1]=s
   if s=='trace_ready\n' then got.ready=true end
  end,flush=function() end}
 local env=setmetatable({arg={'/inert-fixture','unused','1234'},
  io={stdout=out,stderr=out,open=function() return {read=function() return '' end,close=function() return true end} end},
  os={getenv=function(k)
    if k=='DOSBOX_STARTUP_REMAINING_MS' then return '500' end
    if step_case and k=='DOSBOX_VALIDATED_GUARD_ID' then return 'dosbox-selection-guard/1/ghidra-12.2' end
   end,
   exit=function(code) got.exit=code;error('test launcher exit',0) end}}, {__index=_G})
 env.loadfile=function(path,mode,scope)
  assert(path=='/inert-fixture' and mode=='t' and next(scope)==nil)
  return function() return {limits=limits,descriptor='unused',schema='unused',qualification_teardown=opt,qualification_single_step=opt and step_case} end
 end
 env.require=function(name)
  if not modules[name] then
   local module=assert(loadfile(dir..'/'..name..'.lua','t',env))()
   if name=='host' then
    local owner_run=module.run
    module.run=function(c) got.result=table.pack(owner_run(c));return table.unpack(got.result,1,got.result.n) end
   end
   modules[name]=module
  end
  return modules[name]
 end
 assert(not modules.managed_wire)
 modules.managed_wire=require('managed_wire')
 local ok,why=pcall(assert(loadfile(dir..'/launch.lua','t',env)))
 assert(ok or why=='test launcher exit',tostring(why))
 local function diagnostic(s)
  -- Lua truncates long chunk paths in diagnostics; normalize that one prefix.
  return s and (s:gsub('[^%s\n]+/host%.lua:%d+: ', 'host.lua: '))
 end
 return got,table.concat(events,'|'),diagnostic(table.concat(lines)),diagnostic(got.result[2])
end

local cases={
 -- case, stop, close, reap state, TERM result, KILL result, turn fault, peer EOF
 {'ack','stdin-eof','matched-success','reaped'},
 {'byte','stdin-byte','matched-success','reaped'},
 {'reverse','reverse-terminate','matched-success','reaped'},
 {'refused','stdin-eof','matched-refusal','reaped',nil,nil,true},
 {'unreceived','stdin-eof','enqueued-no-matched-result','reaped',nil,nil,true},
 {'mismatch','stdin-eof','enqueued-no-matched-result','reaped',nil,nil,true},
 {'silent','stdin-eof','enqueued-no-matched-result','reaped'},
 {'pending','stdin-eof','skipped-poison','reaped','returned-success'},
 {'no-owner','stdin-eof','skipped-no-owner'},
 {'term-reap','stdin-eof','matched-success','reaped','returned-success'},
 {'signal-reap','stdin-eof','matched-success','reaped','returned-success','returned-success'},
 {'kill-deadline','stdin-eof','matched-success','unconfirmed','returned-success','returned-failure'},
 {'wait-error','stdin-eof','matched-success','unconfirmed'},
 {'trace-close-error','stdin-eof','matched-success','reaped'},
 {'peer-eof','stdin-eof','matched-success','reaped',nil,nil,nil,true},
 {'wrong-pid','stdin-eof','matched-success','reaped'},
}
for _,c in ipairs(cases) do
 local name,stop,close,state,term,kill,fault,eof=table.unpack(c,1,8)
 local stock,orig,orig_out,orig_why=run(base,nil,name)
 for _,opt in ipairs({false,true}) do
  local observed,events,out,why=run(overlay,opt or nil,name)
  local r=observed.result
  assert(events==orig and out==orig_out and observed.exit==stock.exit,
   name..': behavior changed: '..out..' vs '..orig_out..' events equal='..tostring(events==orig))
  assert(r[1]==stock.result[1] and why==orig_why and r.n==(opt and 4 or 3),name..': result changed')
  local report=r[3]
  assert((report and report.state)==state,name..': report')
  if report then
   for k,v in pairs(report) do assert(stock.result[3][k]==v,name..': '..k) end
   for k,v in pairs(stock.result[3]) do assert(report[k]==v,name..': '..k) end
  end
  if opt then
   local q=r[4]
   local function field(key,value) assert(q[key]==value,name..': '..key..' got '..tostring(q[key])) end
   field('stop',stop);field('close',close)
   if stop=='reverse-terminate' then field('pending_at_stop',nil)
   else field('pending_at_stop',name=='pending') end
   field('turn_fault',fault);field('managed_peer_eof',eof)
   field('term',term or 'not-attempted');field('kill',kill or 'not-attempted')
   field('trace_close',name=='trace-close-error' and 'unknown' or 'returned-success')
   field('generation',(close:match('^matched') or close:match('^enqueued')) and 3 or nil)
   field('child_close_io_returned',state and true or nil)
   field('child_pid',state and 23 or nil)
   field('reap_pid_join',state=='reaped' and name~='wrong-pid' and 'owner-pid-match' or 'unknown')
   local child_close=events:find('child-close-io',1,true)
   local trace_close=assert(events:find('trace-close',1,true))
   assert(not child_close or child_close<trace_close)
   if name=='signal-reap' then assert(report.kind=='signal' and report.value==9) end
   if name=='term-reap' then assert(report.kind=='exit' and report.value==0) end
  end
 end
 print('PASS stock/default-off/opt-in '..name)
end
local retained=io.open(overlay..'/teardown_sink.lua','r')
if retained then
 retained:close()
 for _,case in ipairs({'step-ok','step-other-load','step-conflict','step-sink-loss'}) do
  local stock,events,out=run(base,nil,case)
  for _,opt in ipairs({false,true}) do
   local obs,e,o=run(overlay,opt or nil,case)
   assert(stock.result[1] and obs.result[1] and e==events and o==out,case..': behavior')
   assert((obs.sink~=nil)==opt,case..': sink call')
   if opt then
    local s=obs.sink.step
    if case=='step-other-load' or case=='step-conflict' then assert(not s) else
     assert(s and s.admission==3 and s.consumed==4 and s.load==7 and s.before==0 and s.snap==2 and s.tx==3)
    end
   end
  end
  print('PASS '..case)
 end
end
