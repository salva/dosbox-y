#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Materialize the teardown-only review overlay from exact ingress members."""
import hashlib
from pathlib import Path
import sys

BASE = {
    'host.lua': '9a2eaeb9250f96748679556cd72fc0ce36bd51cdcab1a8fec6e856e3d4fe11b1',
    'lifecycle.lua': 'a09fe099cbbeb221d4eead1d63f4ff72014607d412f6c990ddd1593aced3e11c',
    'launch.lua': 'f5921df5401bc2a336c5b58e8924dde12086eb8c8d27db5f9ce698c725b29dc2',
}


def replace(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f'nonunique anchor: {old!r}')
    return text.replace(old, new)


def host(text):
    text = replace(text, ' local failure\n', ''' local failure
 -- Qualification only: fixed semantic fields, returned after owner shutdown.
 local q
 if c.qualification_teardown==true then
  q={stop='not-observed',close='not-attempted',term='not-attempted',kill='not-attempted'}
 end
''')
    text = replace(text, '  disposing=true\n', '''  disposing=true
  if q then
   q.close=not owner and 'skipped-no-owner' or poison and 'skipped-poison' or 'not-attempted'
  end
''')
    text = replace(text, "   assert(not m.pending,'Close cannot overtake an exchange')\n", '''   if q then q.close=m.pending and 'skipped-pending' or 'attempted' end
   assert(not m.pending,'Close cannot overtake an exchange')
''')
    text = replace(text, "    assert(v.status=='ok','Close refused');close_replied=true\n   end)\n", '''    if q then q.close=v.status=='ok' and 'matched-success' or 'matched-refusal' end
    assert(v.status=='ok','Close refused');close_replied=true
   end)
   if q then q.close='enqueued-no-matched-result';q.generation=m.generation end
''')
    text = replace(text, '  pid,childfd=owner:fds()\n', '''  pid,childfd=owner:fds()
  if q then owner.teardown_observation=q;q.child_pid=pid end
''')
    text = replace(text, '  if not disposing and c.stop_requested and c.stop_requested() then\n', '''  local stop,source
  if not disposing and c.stop_requested then stop,source=c.stop_requested() end
  if stop then
   if q then
    q.stop=(source=='stdin-eof' or source=='stdin-byte') and source or 'stop-predicate'
    q.pending_at_stop=m.pending~=nil
   end
''')
    text = replace(text, "     t:reply();reverse_refresh=nil;dispose(false)\n", '''     if q then q.stop='reverse-terminate' end
     t:reply();reverse_refresh=nil;dispose(false)
''')
    text = replace(text, '   failure=failure or tostring(again)\n', '''   if q then q.turn_fault=true end
   failure=failure or tostring(again)
''')
    text = replace(text, '       if wire==m and close_replied and not m.pending then fd_closed=true\n', '''       if wire==m and close_replied and not m.pending then
        fd_closed=true
        if q then q.managed_peer_eof=true end
''')
    text = replace(text, " require('posix.unistd').close(fd)\n", ''' local trace_close=require('posix.unistd').close(fd)
 if q then q.trace_close=trace_close==0 and 'returned-success' or 'unknown' end
''')
    return replace(text, ' return not failure,failure,report\n', ''' if q then
  q.reap_pid_join=report and report.state=='reaped' and q.child_pid~=nil
   and q.child_pid==report.pid and 'owner-pid-match' or 'unknown'
  return not failure,failure,report,q
 end
 return not failure,failure,report
''')


def lifecycle(text):
    for state in ('reaped', 'unconfirmed'):
        anchor = f"        self.phase = '{state}'; self.child:close_io()\n"
        text = replace(text, anchor, anchor + '''        if self.teardown_observation then
            self.teardown_observation.child_close_io_returned = true
        end
''')
    text = replace(text, '    local ok, why = self.child:signal(sig)\n', '''    local ok, why = self.child:signal(sig)
    if self.teardown_observation then
        self.teardown_observation[sig == 15 and 'term' or 'kill'] = ok and 'returned-success' or 'returned-failure'
    end
''')
    return text


def launch(text):
    return replace(text, '  if value then return true end\n', '''  if value then
   if c.qualification_teardown==true then
    return true,value=='' and 'stdin-eof' or 'stdin-byte'
   end
   return true
  end
''')


def main(base, out):
    base, out = Path(base), Path(out)
    inputs = {name: (base / name).read_bytes() for name in BASE}
    for name, data in inputs.items():
        if hashlib.sha256(data).hexdigest() != BASE[name]:
            raise ValueError(f'wrong input: {name}')
    outputs = {name: transform(inputs[name].decode()).encode() for name, transform in
               [('host.lua', host), ('lifecycle.lua', lifecycle), ('launch.lua', launch)]}
    out.mkdir()  # new destination only; nothing in the runtime tree is changed
    for name, data in outputs.items():
        (out / name).write_bytes(data)


if __name__ == '__main__':
    main(*sys.argv[1:])
