#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Emit standalone default-off retention candidates; never install them."""
from pathlib import Path
import hashlib
import sys

import materialize_teardown_overlay as base
from observe_single_step import observe_step


def java(text):
    r = base.replace
    text = r(text, '    private final Process process;\n', '''    private final Process process;
    // Qualification only. A missing event is not a reason to wait.
    record TimedResult<T>(long nanos, T result) { }
    static final class TeardownObservation {
        final ProcessHandle host;
        volatile TimedResult<Boolean> stdinClose, stdoutEof, stderrEof;
        volatile TimedResult<Integer> hostExit;
        TeardownObservation(ProcessHandle host) { this.host = host; }
    }
    private final TeardownObservation teardown;
    TeardownObservation teardownObservation() { return teardown; }
''')
    text = r(text, '        process = builder.start();\n', '''        boolean qualify = Boolean.getBoolean("dosbox.qualification.teardown");
        process = builder.start();
        teardown = qualify ? new TeardownObservation(process.toHandle()) : null;
''')
    text = r(text, '                if (control && line.size() != 0)\n', '''                if (teardown != null) {
                    var eof = new TimedResult<>(System.nanoTime(), true);
                    if (control) teardown.stdoutEof = eof;
                    else teardown.stderrEof = eof;
                }
                if (control && line.size() != 0)
''')
    text = r(text, '''                try { process.getOutputStream().close(); }
                catch (IOException ignored) { /* Closed stdin is not an exit receipt. */ }
''', '''                try {
                    process.getOutputStream().close();
                    if (teardown != null)
                        teardown.stdinClose = new TimedResult<>(System.nanoTime(), true);
                }
                catch (IOException ignored) {
                    if (teardown != null)
                        teardown.stdinClose = new TimedResult<>(System.nanoTime(), false);
                }
''')
    return r(text, '                if (!process.isAlive()) {\n', '''                if (!process.isAlive()) {
                    if (teardown != null)
                        teardown.hostExit = new TimedResult<>(System.nanoTime(), process.exitValue());
''')


LUA_SINK = '''-- SPDX-License-Identifier: GPL-2.0-or-later
-- Lossy: one datagram, no filesystem write, reply, retry, or exit dependency.
local socket=require('posix.sys.socket')
local fcntl=require('posix.fcntl')
local u=require('posix.unistd')
return function(path,q,report)
 local function value(v) return v==nil and '-' or tostring(v) end
 local line=table.concat({'teardown-v1',u.getpid(),value(q.child_pid),q.stop,q.close,
  value(q.generation),q.term,q.kill,value(q.pending_at_stop),value(q.turn_fault),
  value(q.managed_peer_eof),value(q.child_close_io_returned),value(q.trace_close),
  q.reap_pid_join,value(report and report.state),value(report and report.pid),
  value(report and report.kind),value(report and report.value)},' ')
 local s=q.step
 if s then
  line=line..' '..table.concat({'step-v1',s.admission,s.consumed,s.load,
   s.before,s.snap,s.tx},' ')
 end
 local fd=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM,0)
 if not fd then return end
 pcall(function()
  if fcntl.fcntl(fd,fcntl.F_SETFL,fcntl.O_NONBLOCK)==0 then
   socket.sendto(fd,line,{family=socket.AF_UNIX,path=path})
  end
 end)
 u.close(fd)
end
'''


def launcher(text):
    return base.replace(base.launch(text), "local ok,why=require('host').run(c)\n", '''local sink
if c.qualification_teardown==true then
 local loaded,f=pcall(require,'teardown_sink')
 if loaded then sink=f end
end
local ok,why,report,q=require('host').run(c)
if q and sink then
 pcall(sink,'/tmp/guarded-combined/receipts/teardown.sock',q,report)
end
''')


def checked(path, sha):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != sha:
        raise ValueError(f'wrong input: {path.name}')
    return data.decode()


def main(lua_base, java_base, dest):
    lua_base, java_base, dest = map(Path, (lua_base, java_base, dest))
    texts = {name: checked(lua_base / name, digest) for name, digest in base.BASE.items()}
    name = 'OwnedLuaProcess.java'
    source = checked(java_base / name, '87150316b168203a702594d141b92e7048930f59aa11135f9b5a2b9bd28b5a10')
    dest.mkdir()
    for filename, contents in {'host.lua': observe_step(base.host(texts['host.lua'])),
            'lifecycle.lua': base.lifecycle(texts['lifecycle.lua']),
            'launch.lua': launcher(texts['launch.lua']), 'teardown_sink.lua': LUA_SINK,
            name: java(source)}.items():
        (dest / filename).write_text(contents)


if __name__ == '__main__':
    main(*sys.argv[1:])
