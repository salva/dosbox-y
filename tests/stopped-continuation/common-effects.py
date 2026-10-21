"""Common effect boundaries with real singleton admission; CPU/storage doubles.
Not real-emulator qualification. Every effect function below is extracted intact.
"""
import os, pathlib, subprocess
root=pathlib.Path(__file__).resolve().parents[2]
def function(s, signature):
 a=s.index(signature);i=s.index('{',a)+1;depth=1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
owner=(root/'src/debug/debug.cpp').read_text()
common=(root/'src/debug/debug_common.cpp').read_text()
cpp=r'''
#include "debug_common.h"
#include "native_control_owner.h"
#include <cassert>
#include <cstring>
#include <cctype>
#include <cstdint>
#include <initializer_list>
#include <cstdio>
static NativeDebug::Execution native_execution;
static NativeDebug::Attachment instrumentation_attachment;
static bool debugging=true,debug_running=false,poison=false;
static bool DEBUG_ContinuationUnavailable(){return poison;}
static MachineService::Denial admission=MachineService::Denial::None;
MachineService::Denial DOSBOX_MachineContextAdmission(){return admission;}
NativeControl::Owner &NativeControl::owner(){static Owner owner;return owner;}
static bool DEBUG_NativeExecutionInFlight(){return native_execution.state()!=NativeDebug::State::Empty;}
static DebuggerStatus DebuggerStatusValue{};
DebuggerStatus Debugger_GetStatus(){DebuggerStatusValue.stopped=debugging&&!debug_running;return DebuggerStatusValue;}
using Bitu=uint32_t;
static uint32_t reg_eax,reg_ebx,reg_ecx,reg_edx,reg_esi,reg_edi,reg_ebp,reg_esp,reg_eip;
static uint16_t reg_ax,reg_bx,reg_cx,reg_dx,reg_si,reg_di,reg_bp,reg_sp,reg_ip;
static uint8_t reg_al,reg_ah,reg_bl,reg_bh,reg_cl,reg_ch,reg_dl,reg_dh;
enum {cs,ds,es,fs,gs,ss,CF,PF,AF,ZF,SF,TF,IF,DF,OF};
static uint32_t flags=0;static uint16_t segments[6];
static void SegSet16(int s,uint16_t v){segments[s]=v;}
static constexpr Bitu FMASK_ALL=0xffffffff;
static void CPU_SetFlags(Bitu v,Bitu mask){flags=(flags&~mask)|(v&mask);}
#define SETFLAGBIT(bit,v) do {if(v)flags|=(1u<<bit);else flags&=~(1u<<bit);}while(0)
static void FillFlags(){}
static uint64_t bp=0;static bool once=false;
struct CBreakpoint {
 static CBreakpoint* AddBreakpoint(uint16_t,uint32_t,bool,DebuggerBreakpointOwner,bool,const char*){bp=71;static CBreakpoint b;return &b;}
 static bool HasVisiblePermanentPhysBreakpointAt(uint64_t){return bp;}
 uint64_t GetId(){return bp;}
 static bool MarkOnce(uint64_t id,DebuggerBreakpointOwner){if(id!=bp)return false;once=true;return true;}
 static bool DeleteById(uint64_t id,DebuggerBreakpointOwner,bool* cleared){if(id==bp){bp=0;if(cleared)*cleared=true;}return true;}
 static uint32_t DeleteOwned(DebuggerBreakpointOwner){auto n=bp?1:0;bp=0;return n;}
};
using PhysPt=uint64_t;
'''
cpp+=function(owner,'bool DEBUG_AdmitNativeEffect(')+'\n'
cpp+=r'''
#include <vector>
static bool agent_trace_active=false;
static uint32_t agent_trace_remaining=0;
static uint64_t agent_trace_owner=0;
static std::vector<int> agent_trace_events;
static NativeDebug::Attachment DEBUG_AttachNativeExecution(NativeDebug::Frontend f,uint64_t p){return native_execution.attach(f,p);}
MachineService::Owner DOSBOX_MachineServiceOwner(){return {MachineService::Kind::RootGuest,17,1};}
'''
for signature in ['bool DEBUG_AgentStartTrace(const uint32_t instruction_count)\n{', 'bool DEBUG_AgentStopTrace(uint32_t* event_count)\n{']:
 cpp+=function(owner,signature)+'\n'
for signature in ['static bool Debugger_RegisterNameEquals(', 'static bool Debugger_RegisterValueFits(', 'DebuggerRegisterSetFailure Debugger_SetRegister(']:
 cpp+=function(common,signature)+'\n'
for signature in ['DebuggerBreakpointFailure Debugger_BreakpointSet(', 'bool Debugger_BreakpointOnce(', 'DebuggerBreakpointFailure Debugger_BreakpointClear(', 'DebuggerBreakpointFailure Debugger_BreakpointClearOwned(']:
 cpp+=function(owner,signature)+'\n'
cpp+=r'''
int main(){
 const auto selected=native_execution.attach(NativeDebug::Frontend::Bridge,41);
 assert(selected.serial && !native_execution.attach(NativeDebug::Frontend::Interactive).serial);
 DebuggerAddress address{};address.valid=true;address.seg=0x1000;address.off=0x20;address.resolved=0x10020;
 DebuggerBreakpointCreateOptions options{};options.owner=DebuggerBreakpointOwner::Ncurses;options.enabled=true;
 uint64_t id=0;
 assert(Debugger_SetRegister("ax",0x1234,selected)==DebuggerRegisterSetFailure::None);
 assert(Debugger_BreakpointSet(address,options,&id,selected)==DebuggerBreakpointFailure::None && id==71);
 for(auto foreign:{NativeDebug::Attachment{},NativeDebug::Attachment{UINT64_MAX}}){
  id=99;bool cleared=true;uint32_t count=99;
  assert(Debugger_SetRegister("ax",0x5678,foreign)==DebuggerRegisterSetFailure::NotStopped);
  assert(Debugger_BreakpointSet(address,options,&id,foreign)==DebuggerBreakpointFailure::PermissionDenied && !id);
  assert(!Debugger_BreakpointOnce(bp,options.owner,foreign));
  assert(Debugger_BreakpointClear(bp,options.owner,&cleared,foreign)==DebuggerBreakpointFailure::PermissionDenied && !cleared);
  assert(Debugger_BreakpointClearOwned(options.owner,&count,foreign)==DebuggerBreakpointFailure::PermissionDenied && !count);
  assert(reg_ax==0x1234 && bp==71 && !once);
 }
 assert(Debugger_BreakpointOnce(bp,options.owner,selected) && once);
 uint32_t count=0;
 assert(Debugger_BreakpointClearOwned(options.owner,&count,selected)==DebuggerBreakpointFailure::None && count==1 && !bp);
 // An unrelated live state lease closes ordinary edit admission. Never release
 // it as a side effect of rejecting a command or detaching an execution slot.
 using namespace MachineService;
 Owner machine{Kind::ShellExecGuest,17,2};
 assert(NativeControl::owner().acquire({17,3},machine,Relation::Current,3,true)==NativeControl::Admission::ok);
 assert(Debugger_SetRegister("ax",7,selected)==DebuggerRegisterSetFailure::NotStopped && reg_ax==0x1234);
 assert(NativeControl::owner().busy());
 assert(NativeControl::owner().release(NativeControl::owner().lease()));
 // Trace admission cannot bypass the selected bridge, even at common native
 // entry points. After actual detach, Agent may start and stop while running.
 uint32_t events=99;
 assert(!DEBUG_AgentStartTrace(3));
 assert(!DEBUG_AgentStopTrace(&events) && events==0);
 assert(native_execution.detach(selected));
 assert(DEBUG_AgentStartTrace(3));
 agent_trace_events.push_back(1);debug_running=true;
 assert(DEBUG_AgentStopTrace(&events) && events==1 && !agent_trace_active && !agent_trace_remaining && !agent_trace_owner);
 puts("PASS exact common setter/breakpoint effects: foreign refusal unchanged facts, selected edits, live state lease refusal");
}
'''
w=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'common-effect-boundaries';w.mkdir(exist_ok=True)
(w/'check.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-I'+str(root/'include'),'-I'+str(root/'src/debug'),'-I'+str(root),str(w/'check.cpp'),'-o',str(w/'check')],check=True)
subprocess.run([str(w/'check')],check=True)
