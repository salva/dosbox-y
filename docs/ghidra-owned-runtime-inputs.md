# Unexecuted native runtime inputs
For E=/tmp/card-t-c-b-consumer-GWQH8X, dedicated launcher properties are:
`-Ddosbox.lua=E/runtime/bin/lua5.4`
`-Ddosbox.launch.entry=E/runtime/share/dosbox-ghidra/lua/5.4/launch.lua`
`-Ddosbox.launch.config=E/session/host.lua`
Expand E to the absolute root, not literal E. Environment:
`LUA_PATH=E/runtime/share/dosbox-ghidra/lua/5.4/?.lua;E/runtime/share/dosbox-x/lua/5.4/?.lua;E/mcp-modules/?.lua;E/mcp-modules/?/init.lua`
`LUA_CPATH=E/runtime/lib/dosbox-ghidra/lua/5.4/?.so`
`LD_LIBRARY_PATH=E/runtime/lib/dosbox-ghidra:/work/dosbox-y/.saivage/work/cards/card-t-c-b/shell/baseline/gui-deps/extracted/usr/lib/x86_64-linux-gnu`
DISPLAY must name a newly owned live X server (candidate host.lua uses :177, now stopped). Parent must establish exclusive native/trace ownership, resolve discovery and qualify config before launch. Do not run launch.lua directly: validated Java coupling supplies startup deadline and guard identity. This file is candidate configuration, not an executed or approved runtime recipe.
