-- Offline review input for a new guest; not a launch descriptor.
local root = '/tmp/guarded-combined'
local limits = '{"input_bytes":1048576,"values_bytes":1048576,' ..
    '"diagnostic_bytes":65536,"max_depth":64,"worker_bytes":4194304,' ..
    '"response_bytes":16777216,"output_bytes":33554432}'
return {
    descriptor = root .. '/runtime/share/dosbox-ghidra/trace.pb',
    schema = root .. '/runtime/share/dosbox-ghidra/schema.xml',
    limits = {input_bytes=1048576, values_bytes=1048576, diagnostic_bytes=65536,
        max_depth=64, worker_bytes=4194304, response_bytes=16777216, output_bytes=33554432},
    argv = {root .. '/runtime/bin/dosbox-x', '-conf', root .. '/session/dosbox.conf',
        '-lua-driver-session', '-lua-driver-program', 'C:/TINY.COM'},
    environment = {
        'HOME=' .. root .. '/native-home',
        'TMPDIR=' .. root .. '/native-tmp',
        'XDG_RUNTIME_DIR=' .. root .. '/native-run',
        'DISPLAY=:292',
        'XAUTHORITY=' .. root .. '/run/.Xauthority',
        'TERM=xterm',
        'SDL_AUDIODRIVER=dummy',
        'LUA_PATH=' .. root .. '/runtime/share/dosbox-x/lua/5.4/?.lua;' ..
            root .. '/mcp-modules/?.lua;' .. root .. '/mcp-modules/?/init.lua',
        'LUA_CPATH=',
        'LUA_REPL_MCP_SESSION_FD=3',
        'LUA_REPL_MCP_ALLOCATION_GENERATION=1',
        'LUA_REPL_MCP_LIMITS=' .. limits,
    },
}
