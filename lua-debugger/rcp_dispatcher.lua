-- DOSBox-X Lua debugger RCP/0 dispatcher.
--
-- This module is intentionally a small, offline, synchronous request dispatcher.
-- It does not open transports or poll asynchronously.  A later transport can feed
-- decoded request tables or NDJSON lines into dispatch/process_line while this Lua
-- code is running from an existing debugger-safe stopped state.

local M = {}
-- Distinct non-table identity: retain every JSON null member/array position.
-- Private marker is never invoked; schema type/callback checks reject it where
-- a value is required. Encoder recognizes it for lossless error responses.
local JSON_NULL = function() end
local JSON_ARRAY = {} -- preserve decoded empty-array type for args checks

M.RCP_VERSION = "0.1"
M.SERVER = "dosbox-x-lua-rcp"
M.MODE = "stopped-sync"
M.MAX_LINE_BYTES = 65536
M.MAX_MEM_READ = 4096
M.MAX_DISASM_COUNT = 256
M.MAX_STEP_COUNT = 1000
M.MAX_INSTRUCTION_LIMIT = 1000000
M.DEFAULT_INSTRUCTION_LIMIT = 100000

M.CAPABILITIES = {
	"hello",
	"version",
	"status",
	"reg_read",
	"regs_read",
	"set_reg",
	"addr",
	"addr_text",
	"mem_read",
	"disasm",
	"bp_set",
	"bp_clear",
	"bp_list",
	"capture_dir",
	"step",
	"run_until_event",
}

local command_args = {
	hello = { client = true },
	version = {},
	status = {},
	reg_read = { name = true },
	regs_read = {},
	set_reg = { name = true, value = true },
	addr = { value = true },
	addr_text = { seg = true, off = true },
	mem_read = { addr = true, len = true, encoding = true },
	disasm = { addr = true, count = true },
	bp_set = { addr = true, label = true },
	bp_clear = { bp_id = true },
	bp_list = {},
	capture_dir = {},
	step = { count = true },
	run_until_event = { instruction_limit = true, stop_on_exit = true, stop_on_error = true },
}

local forbidden_commands = {
	mem_dump = true,
	run = true,
	run_until = true,
	run_until_addr = true,
	run_until_break = true,
	run_until_int = true,
	run_until_trap = true,
	run_until_fileio = true,
	run_until_file_io = true,
	next = true,
	continue = true,
	resume = true,
	reg_write = true,
	set_register = true,
	mem_write = true,
	write_mem = true,
	poke = true,
	mem_read_batch = true,
	mem_write_batch = true,
	mem_dump_file = true,
	dump_mem = true,
	bp_clear_all = true,
	watch = true,
	watchpoint = true,
	trap = true,
	fileio = true,
	screenshot = true,
}

local callback_keys = {
	callback = true,
	on_event = true,
	on_hit = true,
	on_breakpoint = true,
	filter = true,
	predicate = true,
	watch = true,
	watchpoint = true,
	trap = true,
	fileio = true,
	file_io = true,
}

local request_fields = {
	id = true,
	rcp = true,
	cmd = true,
	args = true,
	client = true,
}

local function is_array(t)
	if type(t) ~= "table" then
		return false
	end
	local max = 0
	local count = 0
	for k in pairs(t) do
		if type(k) ~= "number" or k < 1 or k % 1 ~= 0 then
			return false
		end
		if k > max then
			max = k
		end
		count = count + 1
	end
	return max == count
end

local function shallow_copy(t)
	local out = {}
	for k, v in pairs(t) do
		out[k] = v
	end
	return out
end

local empty_object_mt = {}

local function object(t)
	return setmetatable(t or {}, empty_object_mt)
end

local function err_response(id, code, message, details)
	return {
		id = id,
		ok = false,
		error = {
			code = code,
			message = message,
			details = object(details),
		},
	}
end

local function ok_response(id, result)
	return {
		id = id,
		ok = true,
		result = result or {},
	}
end

local function validate_no_callbacks(value, path)
	path = path or "args"
	if type(value) == "function" then
		return false, path .. " must not contain Lua functions/callbacks"
	end
	if type(value) ~= "table" then
		return true
	end
	for k, v in pairs(value) do
		local key = tostring(k)
		if callback_keys[key] then
			return false, path .. "." .. key .. " is a callback-style option"
		end
		local ok, msg = validate_no_callbacks(v, path .. "." .. key)
		if not ok then
			return false, msg
		end
	end
	return true
end

local function validate_unknown_keys(t, allowed, path)
	for k in pairs(t) do
		if type(k) ~= "string" or not allowed[k] then
			return false, "unknown " .. path .. " field: " .. tostring(k)
		end
	end
	return true
end

local function is_integer(n)
	return type(n) == "number" and n % 1 == 0
end

local function require_dbg_function(name)
	if type(dbg) ~= "table" or type(dbg[name]) ~= "function" then
		error("missing dbg." .. name)
	end
	return dbg[name]
end

local function normalize_args(req)
	if req.args == nil then
		return {}
	end
	if type(req.args) ~= "table" or getmetatable(req.args) == JSON_ARRAY or (next(req.args) ~= nil and is_array(req.args)) then
		return nil, "args must be an object"
	end
	return req.args
end

local function hex_encode(bytes)
	return (bytes:gsub(".", function(ch)
		return string.format("%02x", string.byte(ch))
	end))
end

local function is_json_scalar(value)
	local tv = type(value)
	return tv == "string" or tv == "number" or tv == "boolean"
end

local function is_json_safe(value, seen)
	local tv = type(value)
	if tv == "nil" or tv == "string" or tv == "number" or tv == "boolean" then
		return true
	end
	if tv ~= "table" then
		return false
	end
	seen = seen or {}
	if seen[value] then
		return false
	end
	seen[value] = true
	for k, v in pairs(value) do
		if type(k) ~= "string" and type(k) ~= "number" then
			seen[value] = nil
			return false
		end
		if type(k) == "number" and (k < 1 or k % 1 ~= 0) then
			seen[value] = nil
			return false
		end
		if not is_json_safe(v, seen) then
			seen[value] = nil
			return false
		end
	end
	seen[value] = nil
	return true
end

local function call_dbg(fn)
	local ok, result = pcall(fn)
	if not ok then
		return nil, tostring(result)
	end
	return result, nil
end

local function normalize_breakpoint_list(breakpoints)
	if type(breakpoints) ~= "table" or not is_array(breakpoints) then
		return nil, "dbg.bp_list returned non-array result"
	end
	local out = {}
	for i, bp in ipairs(breakpoints) do
		if type(bp) ~= "table" or is_array(bp) then
			return nil, "dbg.bp_list returned non-object breakpoint at index " .. tostring(i)
		end
		local normalized = {}
		for k, v in pairs(bp) do
			if type(k) ~= "string" then
				return nil, "dbg.bp_list returned breakpoint with non-string field at index " .. tostring(i)
			end
			if v ~= nil then
				if not is_json_scalar(v) then
					return nil, "dbg.bp_list returned non-JSON-scalar field " .. k .. " at index " .. tostring(i)
				end
				normalized[k] = v
			end
		end
		out[i] = normalized
	end
	return out, nil
end

local handlers = {}

function handlers.hello(req, args)
	local version = require_dbg_function("version")()
	return ok_response(req.id, {
		server = M.SERVER,
		mode = M.MODE,
		rcp = M.RCP_VERSION,
		dbg_api = version.api,
		version = version,
		capabilities = shallow_copy(M.CAPABILITIES),
		client = args.client or req.client,
	})
end

function handlers.version(req)
	return ok_response(req.id, require_dbg_function("version")())
end

function handlers.status(req)
	return ok_response(req.id, require_dbg_function("status")())
end

function handlers.reg_read(req, args)
	if type(args.name) ~= "string" or args.name == "" then
		return err_response(req.id, "bad_request", "args.name must be a non-empty string")
	end
	local value, dbg_err = call_dbg(function()
		return require_dbg_function("reg")(args.name)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	return ok_response(req.id, { name = args.name, value = value })
end

function handlers.regs_read(req)
	return ok_response(req.id, require_dbg_function("regs")())
end

function handlers.set_reg(req, args)
	if type(args.name) ~= "string" or args.name == "" then
		return err_response(req.id, "bad_request", "args.name must be a non-empty string")
	end
	if not is_json_scalar(args.value) then
		return err_response(req.id, "bad_request", "args.value must be a JSON scalar string, number, or boolean")
	end
	local _, dbg_err = call_dbg(function()
		return require_dbg_function("set_reg")(args.name, args.value)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	return ok_response(req.id, { name = args.name, set = true })
end

function handlers.addr(req, args)
	if type(args.value) ~= "string" and type(args.value) ~= "table" then
		return err_response(req.id, "bad_request", "args.value must be a string or object")
	end
	if type(args.value) == "table" and is_array(args.value) then
		return err_response(req.id, "bad_request", "args.value must be a string or object")
	end
	local resolved, dbg_err = call_dbg(function()
		return require_dbg_function("addr")(args.value)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	if not is_json_safe(resolved) then
		return err_response(req.id, "dbg_error", "dbg.addr returned non-JSON-safe result")
	end
	return ok_response(req.id, { value = resolved })
end

function handlers.addr_text(req, args)
	if not is_integer(args.seg) or args.seg < 0 or args.seg > 0xffff then
		return err_response(req.id, "bad_request", "args.seg must be a non-negative 16-bit integer")
	end
	if not is_integer(args.off) or args.off < 0 or args.off > 0xffff then
		return err_response(req.id, "bad_request", "args.off must be a non-negative 16-bit integer")
	end
	local text, dbg_err = call_dbg(function()
		return require_dbg_function("addr_text")(args.seg, args.off)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	if type(text) ~= "string" then
		return err_response(req.id, "dbg_error", "dbg.addr_text returned non-string result")
	end
	return ok_response(req.id, { text = text })
end

function handlers.mem_read(req, args)
	if type(args.addr) ~= "string" or args.addr == "" then
		return err_response(req.id, "bad_request", "args.addr must be a non-empty string")
	end
	if not is_integer(args.len) or args.len < 1 then
		return err_response(req.id, "bad_request", "args.len must be a positive integer")
	end
	if args.len > M.MAX_MEM_READ then
		return err_response(req.id, "limit_exceeded", "memory read length exceeds RCP policy", { max = M.MAX_MEM_READ })
	end
	local encoding = args.encoding or "hex"
	if encoding ~= "hex" then
		return err_response(req.id, "bad_request", "only hex memory encoding is supported")
	end
	local bytes, dbg_err = call_dbg(function()
		return require_dbg_function("mem_read")(args.addr, args.len)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	return ok_response(req.id, { addr = args.addr, len = #bytes, encoding = "hex", data = hex_encode(bytes) })
end

function handlers.disasm(req, args)
	if type(args.addr) ~= "string" or args.addr == "" then
		return err_response(req.id, "bad_request", "args.addr must be a non-empty string")
	end
	if not is_integer(args.count) or args.count < 1 then
		return err_response(req.id, "bad_request", "args.count must be a positive integer")
	end
	if args.count > M.MAX_DISASM_COUNT then
		return err_response(req.id, "limit_exceeded", "disassembly count exceeds RCP policy", { max = M.MAX_DISASM_COUNT })
	end
	local lines, dbg_err = call_dbg(function()
		return require_dbg_function("disasm")(args.addr, args.count)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	if type(lines) ~= "table" or not is_array(lines) then
		return err_response(req.id, "dbg_error", "dbg.disasm returned non-array result")
	end
	local out = {}
	for i, line in ipairs(lines) do
		if type(line) ~= "string" then
			return err_response(req.id, "dbg_error", "dbg.disasm returned non-string line")
		end
		out[i] = line
	end
	return ok_response(req.id, { addr = args.addr, count = #out, lines = out })
end

function handlers.bp_set(req, args)
	if type(args.addr) ~= "string" or args.addr == "" then
		return err_response(req.id, "bad_request", "args.addr must be a non-empty string")
	end
	if args.label ~= nil and type(args.label) ~= "string" then
		return err_response(req.id, "bad_request", "args.label must be a string when provided")
	end
	local opts = {}
	if args.label ~= nil then
		opts.label = args.label
	end
	local bp_id, dbg_err = call_dbg(function()
		return require_dbg_function("bp_set")(args.addr, opts)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	return ok_response(req.id, { bp_id = bp_id })
end

function handlers.bp_clear(req, args)
	if not is_integer(args.bp_id) or args.bp_id < 1 then
		return err_response(req.id, "bad_request", "args.bp_id must be a positive integer")
	end
	local cleared, dbg_err = call_dbg(function()
		return require_dbg_function("bp_clear")(args.bp_id)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	return ok_response(req.id, { cleared = cleared == true })
end

function handlers.bp_list(req)
	local breakpoints, dbg_err = call_dbg(function()
		return require_dbg_function("bp_list")()
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	local normalized, normalize_err = normalize_breakpoint_list(breakpoints)
	if normalize_err then
		return err_response(req.id, "dbg_error", normalize_err)
	end
	return ok_response(req.id, { breakpoints = normalized })
end

function handlers.capture_dir(req)
	local path, dbg_err = call_dbg(function()
		return require_dbg_function("capture_dir")()
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	if type(path) ~= "string" then
		return err_response(req.id, "dbg_error", "dbg.capture_dir returned non-string result")
	end
	return ok_response(req.id, { path = path, configured = true })
end

function handlers.step(req, args)
	local count = args.count or 1
	if not is_integer(count) or count < 1 then
		return err_response(req.id, "bad_request", "args.count must be a positive integer")
	end
	if count > M.MAX_STEP_COUNT then
		return err_response(req.id, "limit_exceeded", "step count exceeds RCP policy", { max = M.MAX_STEP_COUNT })
	end
	local event, dbg_err = call_dbg(function()
		return require_dbg_function("step")(count)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	return ok_response(req.id, { event = event, status = require_dbg_function("status")() })
end

function handlers.run_until_event(req, args)
	local opts = {}
	if args.instruction_limit ~= nil then
		if not is_integer(args.instruction_limit) or args.instruction_limit < 1 then
			return err_response(req.id, "bad_request", "args.instruction_limit must be a positive integer")
		end
		if args.instruction_limit > M.MAX_INSTRUCTION_LIMIT then
			return err_response(req.id, "limit_exceeded", "instruction_limit exceeds RCP policy", { max = M.MAX_INSTRUCTION_LIMIT })
		end
		opts.instruction_limit = args.instruction_limit
	end
	if args.stop_on_exit ~= nil then
		if args.stop_on_exit ~= true then
			return err_response(req.id, "bad_request", "args.stop_on_exit may only be true when provided")
		end
		opts.stop_on_exit = true
	end
	if args.stop_on_error ~= nil then
		if args.stop_on_error ~= true then
			return err_response(req.id, "bad_request", "args.stop_on_error may only be true when provided")
		end
		opts.stop_on_error = true
	end
	local event, dbg_err = call_dbg(function()
		return require_dbg_function("run_until_event")(next(opts) and opts or nil)
	end)
	if dbg_err then
		return err_response(req.id, "dbg_error", dbg_err)
	end
	return ok_response(req.id, { event = event, status = require_dbg_function("status")() })
end

local live_read={regs_read="regs",reg_read="reg",mem_read="mem_read",disasm="disasm"}
local task_fields={input={action_id=true,deadline_ms=true,events=true},capture={action_id=true,deadline_ms=true},poll={action_id=true},ack={action_id=true},cancel={action_id=true},release={}}
local function live_task(req)
    local args,msg=normalize_args(req)
    if not args then return err_response(req.id,"bad_request",msg) end
    local ok,why=validate_unknown_keys(args,task_fields[req.cmd],"args")
    if not ok then return err_response(req.id,"bad_request",why) end
    ok,why=validate_no_callbacks(args)
    if not ok then return err_response(req.id,"bad_request",why) end
    if req.cmd~="release" and not (req.cmd=="poll" and args.action_id=="@cleanup") and (type(args.action_id)~="string" or #args.action_id<1 or #args.action_id>64 or not args.action_id:match("^[A-Za-z0-9_-]+$")) then
        return err_response(req.id,"bad_request","invalid action_id")
    end
    if req.cmd=="input" or req.cmd=="capture" then
        if not is_integer(args.deadline_ms) or args.deadline_ms<1 or args.deadline_ms>2000 then return err_response(req.id,"bad_request","invalid deadline") end
    end
    if req.cmd=="input" then
        if not is_array(args.events) or #args.events<1 or #args.events>16 then return err_response(req.id,"bad_request","invalid events") end
        local prior=0
        for _,e in ipairs(args.events) do
            if type(e)~="table" or is_array(e) then return err_response(req.id,"bad_request","invalid event") end
            ok,why=validate_unknown_keys(e,{key=true,button=true,x=true,y=true,down=true,after_ms=true},"event")
            if not ok then return err_response(req.id,"bad_request",why) end
            if not is_integer(e.after_ms) or e.after_ms<prior or e.after_ms>1000 then return err_response(req.id,"bad_request","invalid offset") end
            prior=e.after_ms
            local kinds=(e.key~=nil and 1 or 0)+(e.button~=nil and 1 or 0)+((e.x~=nil or e.y~=nil) and 1 or 0)
            if kinds~=1 then return err_response(req.id,"bad_request","ambiguous event") end
            if e.key~=nil then
                if type(e.key)~="string" or type(e.down)~="boolean" then return err_response(req.id,"bad_request","invalid key edge") end
            elseif e.button~=nil then
                if not is_integer(e.button) or e.button<0 or e.button>2 or type(e.down)~="boolean" then return err_response(req.id,"bad_request","invalid button edge") end
            elseif not is_integer(e.x) or not is_integer(e.y) or e.x<0 or e.x>65535 or e.y<0 or e.y>65535 or e.down~=nil then return err_response(req.id,"bad_request","invalid motion") end
        end
    end
    local command=shallow_copy(args);command.op=req.cmd
    local raw,failure=call_dbg(function() return dbg.live.task(command) end)
    if failure then return err_response(req.id,"dbg_error",failure) end
    local decoded_ok,result=pcall(M.json.decode,raw)
    if not decoded_ok then return err_response(req.id,"dbg_error","invalid task receipt") end
    if not result.ok then return err_response(req.id,result.error,"task rejected") end
    return ok_response(req.id,result.data)
end
-- Fixed locally preloaded consumer, not a remote script catalogue.  All address
-- arithmetic is real-mode; reads are ordinary RAM observations, not writer or
-- retirement proof.  One bounded prefix per installation uses existing logs.
local function install_writer_trace(args)
    local baseline = dbg.live.status()
    if not baseline.breakpoint_callbacks then
        error("breakpoint_callbacks unavailable; experimental profile not selected")
    end
    if not baseline.stopped or baseline.mode_reason ~= "deliberate" then
        error("writer_trace requires existing owned deliberate stop")
    end
    local p = args.parameters
    local writer = string.format("%04X:%04X", p.cs, p.ip)
    local record = string.format("%04X:%04X", p.record_seg, p.record_off)
    local id = dbg.bp_set(writer, {label="writer_trace"})
    local seen = 0
    local ok, why = pcall(dbg.on_break, id, function(e)
        if seen < p.sample_limit then
            seen = seen + 1 -- saturating prefix counter; no wrap/repeated logs
            local bytes = dbg.mem_read(record, p.record_len)
            local hex = bytes:gsub(".", function(c) return string.format("%02x", c:byte()) end)
            dbg.logf("writer_trace id=%s sequence=%s cs=%04x ip=%04x data=%s",
                tostring(id), tostring(e.sequence), e.cs, e.ip, hex)
        end
        return false
    end)
    if not ok then
        -- This ID was just created by us. Never clear the entire catalogue.
        dbg.bp_clear(id)
        error(why)
    end
    return {name="writer_trace", breakpoint_ids={tostring(id)},
        baseline_sequence=baseline.breakpoint_callbacks.sequence,
        sample_limit=p.sample_limit}
end

-- Canonical wire identities are strings, never floating-point counters.
local function state_decimal(value)
    if type(value)~="string" or #value<1 or #value>20 or not value:match("^%d+$") then return false end
    if #value>1 and value:sub(1,1)=="0" then return false end
    return #value<20 or value<="18446744073709551615"
end
local function state_hex(value,length)
    return type(value)=="string" and #value==length and value:match("^[0-9a-f]+$")~=nil
end
local function state_file_args(args)
    if type(args)~="table" or is_array(args) then return false end
    local readiness=args.op=="readiness"
    if not readiness and args.op~="inspect" and args.op~="save" and args.op~="load" then return false end
    local allowed=readiness and {op=true,expected=true,profile=true} or
        {op=true,expected=true,operation_id=true,id=true,wall_ms=true,manifest_sha256=args.op=="load"}
    if not validate_unknown_keys(args,allowed,"args") then return false end
    local e=args.expected
    if type(e)~="table" or is_array(e) or not validate_unknown_keys(e,
        {instance_id=true,owner_token=true,state_epoch=true},"expected") or
        not state_hex(e.instance_id,32) or not state_decimal(e.owner_token) or not state_decimal(e.state_epoch) then return false end
    if readiness then return args.profile=="exec-real-ro.v1" end
    for _,key in ipairs({"id","operation_id"}) do
        if type(args[key])~="string" or #args[key]<1 or #args[key]>64 or
            not args[key]:match("^[A-Za-z0-9_-]+$") then return false end
    end
    return is_integer(args.wall_ms) and args.wall_ms>=1 and args.wall_ms<=30000 and
        (args.op~="load" or state_hex(args.manifest_sha256,64))
end

local function dispatch_live(req)
    if req.cmd=="state_file" then
        local args,msg=normalize_args(req)
        if not args or not state_file_args(args) then
            return err_response(req.id,"bad_request",msg or "invalid state_file request")
        end
        if type(dbg)~="table" or type(dbg.live)~="table" or type(dbg.live.state_file)~="function" then
            return err_response(req.id,"unsupported_context","native state-file admission unavailable")
        end
        local result,failure=call_dbg(function() return dbg.live.state_file(args) end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if req.cmd=="script_install" then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local ok,why=validate_unknown_keys(args,{name=true,parameters=true},"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        if args.name~="writer_trace" then return err_response(req.id,"bad_request","unknown preloaded name") end
        local p=args.parameters
        if type(p)~="table" or is_array(p) or getmetatable(p)~=nil then
            return err_response(req.id,"bad_request","parameters must be an object")
        end
        ok,why=validate_unknown_keys(p,{cs=true,ip=true,record_seg=true,record_off=true,record_len=true,sample_limit=true},"parameters")
        if not ok then return err_response(req.id,"bad_request",why) end
        for _,key in ipairs({"cs","ip","record_seg","record_off"}) do
            if not is_integer(p[key]) or p[key]<0 or p[key]>65535 then
                return err_response(req.id,"bad_request","invalid real-mode address")
            end
        end
        if not is_integer(p.record_len) or p.record_len<1 or p.record_len>32 or p.record_off+p.record_len>65536 or
           not is_integer(p.sample_limit) or p.sample_limit<1 or p.sample_limit>32 then
            return err_response(req.id,"bad_request","invalid bounded record/sample limit")
        end
        -- Copy validated scalars: no caller-held mutable table enters callback.
        local params={}
        for k,v in pairs(p) do params[k]=v end
        local result,failure=call_dbg(function() return install_writer_trace({parameters=params}) end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if req.cmd=="checkpoint" then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local ok,why=validate_unknown_keys(args,{op=true,id=true},"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        if (args.op~="save" and args.op~="load") or type(args.id)~="string" or #args.id<1 or #args.id>64 or not args.id:match("^[A-Za-z0-9_-]+$") then
            return err_response(req.id,"bad_request","invalid checkpoint operation/id")
        end
        local result,failure=call_dbg(function() return dbg.live.checkpoint(args) end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if req.cmd=="executable_entry" then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local fields=args.op=="arm" and {op=true,program=true,wall_ms=true} or {op=true,generation=true}
        local ok,why=validate_unknown_keys(args,fields,"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        local result,failure=call_dbg(function() return dbg.live.executable_entry(args) end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if req.cmd=="execution_target" then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local fields=args.op=="arm" and {op=true,cs=true,ip=true,wall_ms=true} or {op=true,generation=true}
        local ok,why=validate_unknown_keys(args,fields,"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        if args.op=="arm" then
            if not is_integer(args.cs) or args.cs<0 or args.cs>65535 or not is_integer(args.ip) or args.ip<0 or args.ip>65535 or not is_integer(args.wall_ms) or args.wall_ms<1 or args.wall_ms>10000 then
                return err_response(req.id,"bad_request","invalid target address/duration")
            end
        elseif args.op=="poll" or args.op=="cancel" then
            if not is_integer(args.generation) or args.generation<1 then return err_response(req.id,"bad_request","invalid generation") end
        else return err_response(req.id,"bad_request","invalid target operation") end
        local result,failure=call_dbg(function() return dbg.live.execution_target(args) end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if req.cmd=="phase" then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local ok,why=validate_unknown_keys(args,{instruction_limit=true,wall_ms=true,cs=true,ip=true},"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        if not is_integer(args.instruction_limit) or args.instruction_limit<1 or args.instruction_limit>10000 or
           not is_integer(args.wall_ms) or args.wall_ms<1 or args.wall_ms>100 then
            return err_response(req.id,"bad_request","invalid phase budgets")
        end
        if (args.cs~=nil) ~= (args.ip~=nil) then return err_response(req.id,"bad_request","both cs and ip required") end
        if args.cs~=nil and (not is_integer(args.cs) or args.cs<0 or args.cs>65535 or
                            not is_integer(args.ip) or args.ip<0 or args.ip>65535) then
            return err_response(req.id,"bad_request","invalid phase address")
        end
        local result,failure=call_dbg(function() return dbg.live.phase(args) end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if req.cmd=="mouse_witness_arm" then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local ok,why=validate_unknown_keys(args,{action_id=true},"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        if type(args.action_id)~="string" or #args.action_id<1 or #args.action_id>64 or not args.action_id:match("^[A-Za-z0-9_-]+$") then
            return err_response(req.id,"bad_request","invalid action_id")
        end
        local result,failure=call_dbg(function() return dbg.live.mouse_witness_arm(args.action_id) end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if task_fields[req.cmd] then return live_task(req) end
    if req.cmd=="status" or req.cmd=="stop" or req.cmd=="resume" then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local ok,why=validate_unknown_keys(args,{},"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        local result,failure=call_dbg(function() return dbg.live[req.cmd]() end)
        if failure then return err_response(req.id,"dbg_error",failure) end
        return ok_response(req.id,result)
    end
    if live_read[req.cmd] then
        local args,msg=normalize_args(req)
        if not args then return err_response(req.id,"bad_request",msg) end
        local ok,why=validate_unknown_keys(args,command_args[req.cmd],"args")
        if not ok then return err_response(req.id,"bad_request",why) end
        ok,why=validate_no_callbacks(args)
        if not ok then return err_response(req.id,"bad_request",why) end
        return handlers[req.cmd](req,args)
    end
    return err_response(req.id,"unsupported_context","command unavailable in live owner")
end

function M.dispatch(req)
	if type(req) ~= "table" or is_array(req) then
		return err_response(nil, "bad_request", "request must be an object")
	end
	local top_ok, top_msg = validate_unknown_keys(req, request_fields, "top-level")
	if not top_ok then
		return err_response(req.id, "bad_request", top_msg)
	end
	if req.id == nil or (type(req.id) ~= "string" and not is_integer(req.id)) then
		return err_response(req.id, "bad_request", "id must be a string or integer")
	end
	if type(req.cmd) ~= "string" or req.cmd == "" then
		return err_response(req.id, "bad_request", "cmd must be a non-empty string")
	end
	if req.rcp == "live-0.2" then
		if req.client~=nil then return err_response(req.id,"bad_request","client unavailable") end
		return dispatch_live(req)
	end
	if req.rcp ~= nil and req.rcp ~= M.RCP_VERSION then
		return err_response(req.id, "unsupported_version", "RCP version not supported", { supported = { M.RCP_VERSION } })
	end
	if forbidden_commands[req.cmd] then
		return err_response(req.id, "unknown_command", "command is not available in RCP/0", { cmd = req.cmd })
	end
	local allowed = command_args[req.cmd]
	local handler = handlers[req.cmd]
	if not handler or not allowed then
		return err_response(req.id, "unknown_command", "unknown command", { cmd = req.cmd })
	end
	local args, args_msg = normalize_args(req)
	if not args then
		return err_response(req.id, "bad_request", args_msg)
	end
	if req.client ~= nil then
		if req.cmd ~= "hello" then
			return err_response(req.id, "bad_request", "client is only allowed on hello")
		end
		if type(req.client) ~= "table" or is_array(req.client) then
			return err_response(req.id, "bad_request", "client must be an object")
		end
	end
	local key_ok, key_msg = validate_unknown_keys(args, allowed, "args")
	if not key_ok then
		return err_response(req.id, "bad_request", key_msg)
	end
	local cb_ok, cb_msg = validate_no_callbacks(args)
	if not cb_ok then
		return err_response(req.id, "bad_request", cb_msg)
	end
	return handler(req, args)
end

-- Minimal JSON support for NDJSON smoke/client harnessing.  It intentionally
-- accepts only JSON values and emits deterministic object keys for common RCP
-- fields so logs are stable enough to inspect by eye.
local json = {}
json.null = JSON_NULL

local function encode_string(s)
	return '"' .. s:gsub('[%z\1-\31\\"]', function(ch)
		local c = string.byte(ch)
		if ch == '"' then return '\\"' end
		if ch == '\\' then return '\\\\' end
		if ch == '\b' then return '\\b' end
		if ch == '\f' then return '\\f' end
		if ch == '\n' then return '\\n' end
		if ch == '\r' then return '\\r' end
		if ch == '\t' then return '\\t' end
		return string.format('\\u%04x', c)
	end) .. '"'
end

local preferred_keys = { "id", "ok", "rcp", "result", "error", "code", "message", "details" }

local function encode_value(v, seen)
	if v == JSON_NULL then return "null" end
	local tv = type(v)
	if tv == "nil" then
		return "null"
	elseif tv == "boolean" then
		return v and "true" or "false"
	elseif tv == "number" then
		return tostring(v)
	elseif tv == "string" then
		return encode_string(v)
	elseif tv == "table" then
		if seen[v] then
			error("cannot encode cyclic table")
		end
		seen[v] = true
		local out = {}
		if next(v) == nil and getmetatable(v) == empty_object_mt then
			seen[v] = nil
			return "{}"
		end
		if is_array(v) then
			for i = 1, #v do
				out[#out + 1] = encode_value(v[i], seen)
			end
			seen[v] = nil
			return "[" .. table.concat(out, ",") .. "]"
		end
		local used = {}
		local function add_key(k)
			if v[k] ~= nil then
				used[k] = true
				out[#out + 1] = encode_string(k) .. ":" .. encode_value(v[k], seen)
			end
		end
		for _, k in ipairs(preferred_keys) do
			add_key(k)
		end
		local rest = {}
		for k in pairs(v) do
			if not used[k] then
				rest[#rest + 1] = k
			end
		end
		table.sort(rest, function(a, b) return tostring(a) < tostring(b) end)
		for _, k in ipairs(rest) do
			out[#out + 1] = encode_string(tostring(k)) .. ":" .. encode_value(v[k], seen)
		end
		seen[v] = nil
		return "{" .. table.concat(out, ",") .. "}"
	end
	error("cannot encode " .. tv)
end

function json.encode(v)
	return encode_value(v, {})
end

local function new_parser(text)
	local p = { text = text, pos = 1, len = #text }
	function p:peek()
		return self.text:sub(self.pos, self.pos)
	end
	function p:skip_ws()
		while self.pos <= self.len and self:peek():match("^[ \t\r\n]$") do
			self.pos = self.pos + 1
		end
	end
	function p:error(msg)
		error(msg .. " at byte " .. self.pos, 0)
	end
	function p:parse_string()
		if self:peek() ~= '"' then self:error("expected string") end
		self.pos = self.pos + 1
		local out = {}
		while self.pos <= self.len do
			local ch = self:peek()
			self.pos = self.pos + 1
			if ch == '"' then return table.concat(out) end
			if ch == "\\" then
				local esc = self:peek()
				self.pos = self.pos + 1
				if esc == '"' or esc == "\\" or esc == "/" then out[#out + 1] = esc
				elseif esc == "b" then out[#out + 1] = "\b"
				elseif esc == "f" then out[#out + 1] = "\f"
				elseif esc == "n" then out[#out + 1] = "\n"
				elseif esc == "r" then out[#out + 1] = "\r"
				elseif esc == "t" then out[#out + 1] = "\t"
				elseif esc == "u" then
					local hex = self.text:sub(self.pos, self.pos + 3)
					if not hex:match("^%x%x%x%x$") then self:error("bad unicode escape") end
					self.pos = self.pos + 4
					local code = tonumber(hex, 16)
					if code < 128 then out[#out + 1] = string.char(code) else self:error("non-ascii unicode escape unsupported") end
				else self:error("bad escape") end
			else
				if ch:byte() < 32 then self:error("unescaped string control") end
				out[#out + 1] = ch
			end
		end
		self:error("unterminated string")
	end
	function p:parse_number()
        local start = self.pos
        local function digit() return self:peek():match("^[0-9]$") ~= nil end
        if self:peek() == "-" then self.pos = self.pos + 1 end
        if self:peek() == "0" then
            self.pos = self.pos + 1
            if digit() then self:error("leading zero in number") end
        else
            if not self:peek():match("^[1-9]$") then self:error("expected number digit") end
            repeat self.pos = self.pos + 1 until not digit()
        end
        if self:peek() == "." then
            self.pos = self.pos + 1
            if not digit() then self:error("expected fraction digit") end
            repeat self.pos = self.pos + 1 until not digit()
        end
        if self:peek() == "e" or self:peek() == "E" then
            self.pos = self.pos + 1
            if self:peek() == "+" or self:peek() == "-" then self.pos = self.pos + 1 end
            if not digit() then self:error("expected exponent digit") end
            repeat self.pos = self.pos + 1 until not digit()
        end
        local n = tonumber(self.text:sub(start, self.pos - 1))
        if n == nil or n ~= n or n == math.huge or n == -math.huge then self:error("number out of range") end
        return n
    end
	function p:literal(word, value)
		if self.text:sub(self.pos, self.pos + #word - 1) ~= word then self:error("expected " .. word) end
		self.pos = self.pos + #word
		return value
	end
	function p:parse_array()
		self.pos = self.pos + 1
		local out = setmetatable({}, JSON_ARRAY)
		self:skip_ws()
		if self:peek() == "]" then self.pos = self.pos + 1; return out end
		while true do
			out[#out + 1] = self:parse_value()
			self:skip_ws()
			local ch = self:peek()
			if ch == "]" then self.pos = self.pos + 1; return out end
			if ch ~= "," then self:error("expected , or ]") end
			self.pos = self.pos + 1
		end
	end
	function p:parse_object()
		self.pos = self.pos + 1
		local out = {}
		self:skip_ws()
		if self:peek() == "}" then self.pos = self.pos + 1; return out end
		while true do
			self:skip_ws()
			local key = self:parse_string()
			self:skip_ws()
			if self:peek() ~= ":" then self:error("expected :") end
			self.pos = self.pos + 1
			if out[key] ~= nil then self:error("duplicate key") end
			out[key] = self:parse_value()
			self:skip_ws()
			local ch = self:peek()
			if ch == "}" then self.pos = self.pos + 1; return out end
			if ch ~= "," then self:error("expected , or }") end
			self.pos = self.pos + 1
		end
	end
	function p:parse_value()
		self:skip_ws()
		local ch = self:peek()
		if ch == '"' then return self:parse_string()
		elseif ch == "{" then return self:parse_object()
		elseif ch == "[" then return self:parse_array()
		elseif ch == "t" then return self:literal("true", true)
		elseif ch == "f" then return self:literal("false", false)
		elseif ch == "n" then return self:literal("null", JSON_NULL)
		elseif ch == "-" or ch:match("%d") then return self:parse_number()
		end
		self:error("unexpected value")
	end
	return p
end

function json.decode(text)
	local p = new_parser(text)
	local value = p:parse_value()
	p:skip_ws()
	if p.pos <= p.len then
		p:error("trailing data")
	end
	return value
end

M.json = json

function M.process_line(line)
	if type(line) ~= "string" then
		return json.encode(err_response(nil, "parse_error", "line must be a string"))
	end
	if #line > M.MAX_LINE_BYTES then
		return json.encode(err_response(nil, "parse_error", "line exceeds maximum length", { max = M.MAX_LINE_BYTES }))
	end
	line = line:gsub("\r?\n$", "")
	local ok, req = pcall(json.decode, line)
	if not ok then
		return json.encode(err_response(nil, "parse_error", tostring(req)))
	end
	return json.encode(M.dispatch(req))
end

function M.process_lines(lines)
	local responses = {}
	for line in lines:gmatch("[^\r\n]+") do
		responses[#responses + 1] = M.process_line(line)
	end
	return table.concat(responses, "\n")
end

-- Live owner uses the same decode/dispatch path, then serializes a completion
-- receipt after native dispatch returns. Native transport never parses JSON.
function M.live_dispatch(line)
    local ok,req=pcall(json.decode,line)
    if not ok then return err_response(nil,"parse_error",tostring(req)) end
    local dispatched,response=pcall(M.dispatch,req)
    if not dispatched then return err_response(req.id,"internal_error",tostring(response)) end
    return response
end
function M.live_finish(response,receipt)
    response.service=receipt
    return json.encode(response)
end

return M
