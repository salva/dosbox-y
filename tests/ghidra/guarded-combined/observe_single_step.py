#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Narrow owner-local Step witness, composed only into a review candidate."""
from materialize_teardown_overlay import replace


def observe_step(text):
    text = replace(text, ' local running=false\n', ''' local step=q and c.qualification_single_step==true and {} or nil
 local function com_load(o)
  if o and o.ordinary_real and o.com.valid and not o.mz.valid then return o.com.identity end
 end
 local running=false
''')
    text = replace(text, '     queue=projection.stopped(r,o,initial,initial and readfile(c.schema) or nil,bytes,result,wait_operation)\n', '''     queue=projection.stopped(r,o,initial,initial and readfile(c.schema) or nil,bytes,result,wait_operation)
     if step and step.consumed and not step.last and not initial and wait_operation=='step' and
        result and result.reason=='step' and step.load==com_load(o) then
      step.last=queue[#queue];step.snap=projection.snap;step.tx=projection.tx
     end
''')
    text = replace(text, '    if #queue==0 then\n', '''    if #queue==0 then
     if step then
      if not ready and q[2]=='reply_activate' then
       step.load=com_load(M.last_observation);step.before=projection.snap
      elseif step.last==q and q[2]=='reply_end_tx' and q[3].txid.id==step.tx and
             projection.snap==step.snap and step.snap>step.before and #t.reverse==0 then
       step.ack=true
      end
     end
''')
    text = replace(text, '   local valid,name,args,readonly=pcall(actions.validate,req)\n', '''   local valid,name,args,readonly=pcall(actions.validate,req)
   if step then
    if step.seen or not valid or name~='step_into' or not step.load or
       #t.reverse~=1 or #t:send_slice()~=0 or projection.snap~=step.before then
     step.conflict=true
    end
    step.seen=true
   end
''')
    text = replace(text, "     native(name=='resume' and 'start_continue' or 'start_step',{},function(v,e)\n", '''     native(name=='resume' and 'start_continue' or 'start_step',{},function(v,e)
      if step and not step.conflict and v==true then step.admission=m.generation-1 end
''')
    text = replace(text, '     M.last_wait=v\n', '''     if step and step.admission and operation=='step' and v.state=='stopped' and v.reason=='step' then
      step.consumed=m.generation-1
     end
     M.last_wait=v
''')
    return replace(text, '  return not failure,failure,report,q\n', '''  if step and not failure and step.ack and not step.conflict and #t.reverse==0 then q.step=step end
  return not failure,failure,report,q
''')
