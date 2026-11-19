-- Offline contract for the two guarded combined inputs. No launch or native calls.
local host = assert(loadfile(assert(arg[1]), 't', {}))()
local root = '/tmp/guarded-combined'
local function at(path) return root .. path end
assert(host.descriptor == at('/runtime/share/dosbox-ghidra/trace.pb'))
assert(host.schema == at('/runtime/share/dosbox-ghidra/schema.xml'))
assert(host.guard_id == nil and host.restore == nil and host.stop_requested == nil)
local receipts = assert(arg[3] == nil or arg[3] == 'qualification')
assert(host.qualification_initial_com_receipt == (arg[3] and receipts))
assert(table.concat(host.argv, '\n') == table.concat({at('/runtime/bin/dosbox-x'),
    '-conf', at('/session/dosbox.conf'), '-lua-driver-session', '-lua-driver-program',
    'C:/TINY.COM'}, '\n'))
local env = {}
for _, assignment in ipairs(host.environment) do
    local key, value = assignment:match('^([A-Z0-9_]+)=(.*)$')
    assert(key and env[key] == nil)
    env[key] = value
end
assert(env.DISPLAY == ':292' and env.XAUTHORITY == at('/run/.Xauthority'))
assert(env.HOME == at('/native-home') and env.TMPDIR == at('/native-tmp') and
    env.XDG_RUNTIME_DIR == at('/native-run'))
assert(env.LUA_PATH == at('/runtime/share/dosbox-x/lua/5.4/?.lua') .. ';' ..
    at('/mcp-modules/?.lua') .. ';' .. at('/mcp-modules/?/init.lua') and env.LUA_CPATH == '')
assert(env.LUA_REPL_MCP_SESSION_FD == '3' and env.LUA_REPL_MCP_ALLOCATION_GENERATION == '1')
local count = 0
for key, value in env.LUA_REPL_MCP_LIMITS:gmatch('"([a-z_]+)":(%d+)') do
    assert(host.limits[key] == tonumber(value))
    count = count + 1
end
assert(count == 7)
local profile = assert(io.open(assert(arg[2]), 'r'))
assert(profile:read('a'):match('%[autoexec%]\n(.*)$') == 'mount c "' .. at('/drive') .. '"\nc:\nTINY.COM\n')
assert(profile:close())
print('guarded combined inert configuration: PASS')
