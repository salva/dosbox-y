-- Experimental additive-field negotiation only. Not a PM carrier or a second
-- parser. Existing LIVE envelope/status schema still belongs to its consumer.
local M={}
local function exact(t,required,optional)
 assert(type(t)=='table','expected object')
 for k in pairs(t) do assert(required[k] or (optional and optional[k]),'unknown callback field '..tostring(k)) end
 for k in pairs(required) do assert(t[k]~=nil,'missing callback field '..k) end
end
local function counter(v)
 assert(type(v)=='string' and v:match('^%d+$') and (#v==1 or v:sub(1,1)~='0'),'decimal counter required')
 assert(#v<20 or (#v==20 and v<='18446744073709551615'),'counter exceeds uint64')
end
local function receipt(r)
 exact(r,{sequence=true,id=true,hit_count=true,cs=true,ip=true,kind=true,owner=true,disposition=true,diagnostic=true})
 for _,k in ipairs({'sequence','id','hit_count'}) do counter(r[k]) end
 for _,k in ipairs({'cs','ip'}) do assert(type(r[k])=='number' and r[k]%1==0 and r[k]>=0 and r[k]<=65535,'real-mode receipt required') end
 assert(r.kind=='execute' and r.owner=='lua','unsupported receipt profile')
 assert(({suppressed=true,propagated=true,error=true,unsupported=true,bypassed=true})[r.disposition],'invalid disposition')
 assert(type(r.diagnostic)=='string' and #r.diagnostic<=240,'invalid bounded diagnostic')
end
function M.status(s,allow)
 assert(type(s)=='table' and type(s.capabilities)=='table','LIVE status required')
 local caps={};for _,v in ipairs(s.capabilities) do assert(type(v)=='string' and not caps[v],'invalid capability');caps[v]=true end
 if not allow then
  assert(s.breakpoint_callbacks==nil and not caps.breakpoint_callbacks and not caps.script_install,'unnegotiated experimental fields')
  return s
 end
 assert(caps.breakpoint_callbacks and caps.script_install,'experimental capabilities missing')
 local b=s.breakpoint_callbacks
 exact(b,{sequence=true,evaluated=true,suppressed=true,propagated=true,failed=true,overflow=true},{last=true,terminal=true})
 for _,k in ipairs({'sequence','evaluated','suppressed','propagated','failed'}) do counter(b[k]) end
 assert(type(b.overflow)=='boolean','overflow flag required')
 if b.last then receipt(b.last) end
 if b.terminal then receipt(b.terminal);assert(b.terminal.disposition~='suppressed','suppression cannot be terminal') end
 return s
end
function M.install(r,allow)
 assert(allow==true,'installation requires explicit experimental negotiation')
 exact(r,{name=true,breakpoint_ids=true,baseline_sequence=true,sample_limit=true})
 assert(r.name=='writer_trace' and type(r.breakpoint_ids)=='table' and #r.breakpoint_ids==1,'invalid installation')
 for k in pairs(r.breakpoint_ids) do assert(k==1,'invalid ID array') end
 counter(r.breakpoint_ids[1]);assert(r.breakpoint_ids[1]~='0','invalid BP ID')
 counter(r.baseline_sequence)
 assert(type(r.sample_limit)=='number' and r.sample_limit%1==0 and r.sample_limit>=1 and r.sample_limit<=32,'invalid sample limit')
 return r
end
return M
