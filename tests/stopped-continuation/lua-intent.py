"""Real Lua evaluator + native execution slot; no emulator/runtime qualification."""
from pathlib import Path
import os, subprocess
root=Path(__file__).resolve().parents[2]
s=(root/'src/debug/debug_lua.cpp').read_text()
bindings=s[s.index('static bool local_evaluation='):s.index('static int Debugger_LuaLog(')]
commit=s[s.index('    local_evaluation=true;local_intent=false;'):s.index('\n#endif',s.index('    local_evaluation=true;local_intent=false;'))]
cpp=r'''
#include <lua.hpp>
#include <cassert>
#include <cstdio>
#include "native_debug_execution.h"
static NativeDebug::Execution owner;
static NativeDebug::Attachment local_attachment;
static bool predicate_closing=false;
static int decoder_calls=0;
static int finalizer_denials=0;
static bool refuse_commit=false;
static int record_finalizer(lua_State *L){
 assert(!lua_toboolean(L,1));++finalizer_denials;return 0;
}
static NativeDebug::Context DEBUG_NativeExecutionContext(){return owner.context(1);}
static NativeDebug::Attachment DEBUG_AttachNativeExecution(NativeDebug::Frontend f,uint64_t p){return owner.attach(f,p);}
static bool DEBUG_AdmitNativeEffect(NativeDebug::Attachment a){return owner.admits(a) && owner.canEnqueue();}
static const NativeDebug::Result *DEBUG_NativeExecutionResult(NativeDebug::Attachment a){return owner.result(a);}
static bool DEBUG_ReleaseNativeExecutionResult(NativeDebug::Attachment a,uint64_t op){
 return owner.release(a,op);
}
static NativeDebug::Admission DEBUG_RequestNativeExecution(NativeDebug::Request r){
 // Explicit production intent must reach admission unchanged.
 assert(r.attachment.serial);
 if (refuse_commit) return NativeDebug::Admission::UnsafeContext;
 return owner.enqueue(r,owner.context(1),true);
}
static void Debugger_LuaSetIntegerField(lua_State *L,const char *name,lua_Integer n){lua_pushinteger(L,n);lua_setfield(L,-2,name);}
static void PredicateGuard(lua_State*){}
static bool PredicateEnabled(){return false;}
static bool DEBUG_ContinuationUnavailable(){return false;}
static bool Debugger_LuaInLiveService(){return false;}
static uint32_t Debugger_LuaCheckStepCount(lua_State*){return 1;}
static uint32_t Debugger_LuaCheckRunUntilOptions(lua_State*,int,const char*){return 1;}
static void Debugger_LuaCheckStoppedWithMessage(lua_State*,const char*){}
using DebuggerStopEvent=int;
static DebuggerStopEvent Debugger_Step(uint32_t){++decoder_calls;return 0;}
static DebuggerStopEvent Debugger_RunUntilEvent(uint32_t){++decoder_calls;return 0;}
static void Debugger_LuaPushStopEvent(lua_State*,DebuggerStopEvent){}
#define LOG_MSG(...) do{}while(0)
''' + bindings + r'''
static void register_dbg(lua_State *L){
 lua_pushcfunction(L,record_finalizer);lua_setglobal(L,"record_finalizer");
 lua_newtable(L);
 lua_pushcfunction(L,Debugger_LuaStep);lua_setfield(L,-2,"step");
 lua_pushcfunction(L,Debugger_LuaRunUntilEvent);lua_setfield(L,-2,"run_until_event");
 lua_pushcfunction(L,Debugger_LuaRequestStep);lua_setfield(L,-2,"request_step");
 lua_pushcfunction(L,Debugger_LuaExecutionResult);lua_setfield(L,-2,"execution_result");
 lua_pushcfunction(L,Debugger_LuaReleaseExecution);lua_setfield(L,-2,"release_execution");
 lua_setglobal(L,"dbg");
}
static bool evaluate(const char *script_path){
 local_attachment=DEBUG_AttachNativeExecution(NativeDebug::Frontend::Interactive,0);
 auto *L=luaL_newstate();luaL_openlibs(L);register_dbg(L);
''' + commit + r'''
int main(int argc,char **argv){
 assert(argc==5);
 assert(evaluate(argv[4]));assert(owner.canEnqueue() && decoder_calls==2 && finalizer_denials==1);
 decoder_calls=0;
 assert(!evaluate(argv[1]));assert(owner.canEnqueue() && !decoder_calls && finalizer_denials==3);
 assert(owner.admits(local_attachment));
 // Context can be revoked after evaluation but before post-close admission.
 // Refusal must drop only the provisional claim and allow a later evaluation.
 refuse_commit=true;
 assert(!evaluate(argv[2]));assert(owner.canEnqueue() && !decoder_calls && finalizer_denials==4);
 assert(owner.admits(local_attachment));
 refuse_commit=false;
 assert(evaluate(argv[2]));assert(owner.state()==NativeDebug::State::Pending && !decoder_calls && finalizer_denials==5);
 NativeDebug::Request r;assert(owner.activate(1,r));
 // Ordering/result-storage double only: production enters DEBUG_Run once
 // with this CPU-cycle budget, not cycle_budget decoder invocations.
 assert(r.cycle_budget==3);++decoder_calls;
 owner.settle(1,false,0x1234,0x5678);
 assert(evaluate(argv[3]));assert(owner.canEnqueue() && decoder_calls==1);
 puts("PASS real Lua failed-intent abort, post-close commit, retained result and explicit release");
}
'''
work=Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'lua-native-intent'
work.mkdir(parents=True,exist_ok=True)
(work/'check.cpp').write_text(cpp)
(work/'fail.lua').write_text('assert(not pcall(dbg.request_step,0)); assert(not pcall(dbg.request_step,10001)); dbg.request_step(3); assert(not pcall(dbg.request_step,1)); record_finalizer(pcall(dbg.step,1)); record_finalizer(pcall(dbg.run_until_event)); error("abort intent")\n')
(work/'ok.lua').write_text('dbg.request_step(3); setmetatable({}, {__gc=function() record_finalizer(pcall(dbg.request_step,1)) end})\n')
(work/'poll.lua').write_text('local r=dbg.execution_result(); assert(r and not r.failed and r.decoder_calls==1 and r.cs==0x1234 and r.ip==0x5678); assert(dbg.release_execution(r.operation)); assert(dbg.execution_result()==nil)\n')
(work/'closing.lua').write_text('assert(pcall(dbg.step,1)); assert(pcall(dbg.run_until_event)); setmetatable({}, {__gc=function() record_finalizer(pcall(dbg.request_step,1)) end})\n')
flags=subprocess.check_output(['pkg-config','--cflags','--libs','lua5.4'],text=True).split()
subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-I'+str(root/'include'),str(work/'check.cpp'),'-o',str(work/'check')]+flags,check=True)
subprocess.run([str(work/'check'),str(work/'fail.lua'),str(work/'ok.lua'),str(work/'poll.lua'),str(work/'closing.lua')],check=True)
