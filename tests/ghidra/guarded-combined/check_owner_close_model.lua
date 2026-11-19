-- SPDX-License-Identifier: GPL-2.0-or-later
-- Offline model: pinned lifecycle and exact host Dispose closure, using
-- only synthetic child, clock and already-validated wire callbacks.
local lifecycle_path, host_path = ...
local f = assert(io.open(assert(host_path), 'rb'))
local source = assert(f:read('a')); assert(f:close())
local first = assert(source:find(' local function dispose(poison)\n', 1, true))
local last = assert(source:find(' local running=false\n', first, true))
local make_disposer = assert(load([[
return function(owner, m)
 local disposing, close_replied
]] .. source:sub(first, last - 1) .. [[
 return dispose, function() return close_replied == true end
end
]], '@pinned host Dispose closure', 't', {assert=assert}))()

local now, child
local native = {now_ms=function() return now end, spawn=function() return child end}
local lifecycle = assert(loadfile(assert(lifecycle_path), 't', {
    require=function(name) assert(name == 'child_lifecycle'); return native end,
    setmetatable=setmetatable, pcall=pcall,
}))()

local function begin()
    now = 100
    child = {signals={}, closes=0, result={false}}
    function child:reap() return table.unpack(self.result, 1, self.result.n or #self.result) end
    function child:close_io() self.closes = self.closes + 1 end
    function child:signal(sig) self.signals[#self.signals + 1] = sig; return true end
    local wire = {requests=0}
    function wire:request(kind, input, callback)
        assert(kind == 'close' and next(input) == nil and not self.pending)
        self.requests = self.requests + 1
        self.pending, self.deliver = true, function(status)
            self.pending = nil
            callback({status=status})
        end
    end
    local owner = assert(lifecycle.spawn({}, {}))
    local dispose, ack = make_disposer(owner, wire)
    return owner, wire, dispose, ack
end

for _, case in ipairs({'ack', 'refused', 'unreceived', 'poison', 'pending'}) do
    local owner, wire, dispose, ack = begin()
    if case == 'pending' then wire.pending = true end
    dispose(case == 'poison')
    dispose(false) -- existing guard ignores a repeat trigger
    assert(wire.requests == ((case == 'poison' or case == 'pending') and 0 or 1))
    if case == 'ack' then wire.deliver('ok') end
    if case == 'refused' then
        local ok, why = pcall(wire.deliver, 'error')
        assert(not ok and why:find('Close refused', 1, true))
        dispose(true) -- as in the host fault handler, no second dispatch
    end
    assert(ack() == (case == 'ack'))
    child.result = {true, 271, 'exit', 0}
    local r = assert(owner:tick())
    assert(r.state == 'reaped' and r.pid == 271 and r.kind == 'exit' and r.value == 0)
    assert(owner:tick() == r and child.closes == 1 and #child.signals == 0)
    print(case .. ': same structured exit-0 reap, close_ack=' .. tostring(ack()))
end

local owner, wire, dispose, ack = begin()
dispose(false); wire.deliver('ok')
now = 5099; assert(owner:tick() == nil and #child.signals == 0)
now = 5100; assert(owner:tick() == nil and child.signals[1] == 15)
now = 7100; assert(owner:tick() == nil and child.signals[2] == 9)
child.result = {true, 271, 'signal', 9}
local r = assert(owner:tick())
assert(ack() and r.state == 'reaped' and r.pid == 271 and r.kind == 'signal' and r.value == 9)
assert(child.closes == 1 and #child.signals == 2 and wire.requests == 1)
print('ack plus TERM/KILL: structured signal reap, not clean')

owner, wire, dispose, ack = begin()
dispose(false); wire.deliver('ok')
now = 5100; assert(owner:tick() == nil and child.signals[1] == 15)
child.result = {true, 271, 'exit', 0}
r = assert(owner:tick())
assert(ack() and r.state == 'reaped' and r.pid == 271 and r.kind == 'exit' and r.value == 0)
assert(child.closes == 1 and #child.signals == 1 and wire.requests == 1)
print('ack plus TERM: same exit-0 report can hide an escalation decision')

owner, wire, dispose, ack = begin()
dispose(true)
child.result = table.pack(nil, 'synthetic wait failure')
r = assert(owner:tick())
assert(r.state == 'unconfirmed' and r.pid == nil and r.wait_error == 'synthetic wait failure')
assert(not ack() and child.closes == 1 and #child.signals == 0 and wire.requests == 0)
print('wait failure: unconfirmed, no fabricated reap')

owner, wire, dispose, ack = begin()
dispose(true)
assert(owner:tick() == nil and child.signals[1] == 15)
now = 2100; assert(owner:tick() == nil and child.signals[2] == 9)
now = 7100; r = assert(owner:tick())
assert(r.state == 'unconfirmed' and r.pid == nil and not ack())
assert(child.closes == 1 and #child.signals == 2 and wire.requests == 0)
print('kill deadline: unconfirmed, no fabricated reap')
