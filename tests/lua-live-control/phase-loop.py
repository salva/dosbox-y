"""Compile exact owning functions with deterministic decoder/clock dependencies.
No emulator API or alternate execution loop: source extraction fails if anchors
change, and the C++ below calls the extracted production loop/owner transitions.
All compiler intermediates stay in the card work child.
"""
from pathlib import Path
import os, subprocess
root=Path(__file__).resolve().parents[2]
w=Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'phase-loop-check';w.mkdir(exist_ok=True)
def function(source,signature):
 a=source.index(signature);b=source.index('{',a);depth=1;i=b+1
 while depth:
  depth+=(source[i]=='{')-(source[i]=='}');i+=1
 return source[a:i]
common=(root/'src/debug/debug_common.cpp').read_text()
owner=(root/'src/debug/debug.cpp').read_text()
functions='static bool continuation_unavailable=false;\nbool DEBUG_ContinuationUnavailable(){return continuation_unavailable;}\n'+'\n'.join(function(common,s) for s in ['static DebuggerStopEvent Debugger_RunInstructionSlices(', 'DebuggerPhaseResult Debugger_RunPhase(', 'DebuggerStopEvent Debugger_Step(', 'DebuggerStopEvent Debugger_RunUntilEvent('])
# Deterministic clock substitutes only clock calls, not the production control
# flow. This forces elapsed budget without sleeps or expensive guest execution.
functions=functions.replace('std::chrono::steady_clock::now()', 'TestClock::now()')
breakpoint_code=function(owner,'bool CBreakpoint::CheckEnabledBreakpoint(')
transitions='\n'.join(function(owner,s) for s in ['bool Debugger_LiveEffectiveStopped()', 'void Debugger_LiveBeginSlice()', 'void Debugger_LiveEndSlice()', 'void Debugger_LiveError()', 'void Debugger_LivePhaseCompleted(', 'bool Debugger_LiveOwnsStop(', 'bool Debugger_LiveResume('])
cpp=r'''
#include "debug_common.h"
#include "native_control_owner.h"
NativeControl::Owner &NativeControl::owner() { static Owner owner; return owner; }
static bool execution_in_flight=false;
bool DEBUG_NativeExecutionInFlight(){return execution_in_flight;}
#include <cassert>
#include <chrono>
#include <stdexcept>
#include <iostream>
#include <cstring>
#include <list>
using Bitu=unsigned;
static constexpr Bitu debugCallback=77;
static DebuggerStopEvent debugger_pending_stop_event={};
static bool debugger_step_in_progress=false;
static DebuggerRegisters regs={};
static bool stopped=true;
static int returns=0, effect=0, throw_at=0, pending_at=0, callback_at=0, decoder_return=0;
static uint64_t ms=0;
static unsigned clock_cost=0;
struct TestClock {static std::chrono::steady_clock::time_point now() {
 return std::chrono::steady_clock::time_point(std::chrono::milliseconds(ms));}};
DebuggerStatus Debugger_GetStatus() {DebuggerStatus s={};s.stopped=stopped;return s;}
DebuggerRegisters Debugger_GetRegisters(){return regs;}
static void Debugger_ClearStopEvent(DebuggerStopEvent &e){e={};}
static void Debugger_SetStopMessage(DebuggerStopEvent &e,const char *s){strncpy(e.message,s,sizeof(e.message)-1);}
static void Debugger_CaptureCurrentStopLocation(DebuggerStopEvent &e){e.cs=regs.cs;e.ip=regs.ip;}
static uint64_t debugger_stop_sequence=0;
'''+function(common,'static void Debugger_FinalizeStopEvent(')+r'''
static int bp_ip=-1,bp_hits=0;static bool once=false;
static constexpr int BKPNT_PHYSICAL=1;
static unsigned GetAddress(uint16_t seg,uint32_t ip){return seg*16+ip;}
void Debugger_RecordBreakpointStop(uint16_t,uint32_t,uint64_t,DebuggerBreakpointOwner,uint64_t,const char*){
 debugger_pending_stop_event.type=DebuggerStopType::Breakpoint;
}
static uint64_t lastTriggered=0;
struct CBreakpoint {
 static bool CheckEnabledBreakpoint(uint16_t,uint32_t);
 static void DeactivateBreakpoints(){} static void ActivateBreakpointsExceptAt(unsigned){}
 int GetType(){return BKPNT_PHYSICAL;} bool IsEnabled(){return true;}
 unsigned GetLocation(){return 16+bp_ip;} void IncrementHitCount(){++bp_hits;}
 uint64_t GetId(){return 1;} DebuggerBreakpointOwner GetOwner(){return DebuggerBreakpointOwner::Lua;}
 uint64_t GetHitCount(){return bp_hits;} const char *GetLabel(){return "test";}
 bool GetOnce(){return once;} void Activate(bool){}
 ~CBreakpoint(){bp_ip=-1;}
};
static std::list<CBreakpoint*> BPoints;
''' + breakpoint_code + r'''
bool Debugger_CheckBreakpointAt(uint16_t cs,uint32_t ip){
 return CBreakpoint::CheckEnabledBreakpoint(cs,ip);
}
int32_t DEBUG_Run(int32_t n,bool quick){
 assert(n==1 && quick && debugger_step_in_progress);
 ++effect;++regs.ip;ms+=clock_cost;
 if(throw_at==effect)throw std::runtime_error("partial effect");
 ++returns;
 if(pending_at==effect)debugger_pending_stop_event.type=DebuggerStopType::Breakpoint;
 return callback_at==effect?int(debugCallback):decoder_return;
}
static bool live_slice=false,live_decided=false,live_saved_active=false,live_saved_watch=false,live_saved_normal=false;
static bool debugging=true,debug_running=false,runnormal=false,live_error=false,exitLoop=false;
static uint64_t live_stop_token=9,live_stop_started=1,live_stop_finished=0;
static MachineService::Owner owner={MachineService::Kind::ShellExecGuest,9,2};
MachineService::Owner DOSBOX_MachineServiceOwner(){return owner;}
static void DEBUG_EnterCommonStoppedState(){debugging=true;debug_running=false;runnormal=false;stopped=true;}
static uint64_t Debugger_LiveHostNow(){return ms+1;}
static Bitu Debugger_LiveIdle(){return 0;}
static void DOSBOX_SetLoop(Bitu(*)()){}
static void DOSBOX_SetNormalLoop(){stopped=false;}
static void ExecutionFinish(const char*){}
static struct {bool terminal_valid=false;} predicate_summary;
static uint32_t reg_eip=0;
static uint16_t cs=0;static unsigned SegPhys(unsigned n){return n*16;}

'''+functions+'\n'+transitions+r'''
static void reset(){
 continuation_unavailable=false;regs={};regs.cs=1;ms=0;clock_cost=0;effect=returns=throw_at=pending_at=callback_at=decoder_return=0;
 for(auto bp:BPoints){delete bp;} BPoints.clear();bp_ip=-1;bp_hits=0;once=false;debugger_step_in_progress=false;stopped=true;
 live_slice=false;live_decided=false;debugging=true;debug_running=runnormal=live_error=false;
 live_stop_token=9;owner.token=9;live_stop_started=1;live_stop_finished=0;
}
static void install(int ip,bool temporary=false){bp_ip=ip;once=temporary;BPoints.push_back(new CBreakpoint);}
static void latch(const DebuggerPhaseResult &p,bool error){
 assert(!debugger_step_in_progress);
 Debugger_LivePhaseCompleted(p.event);Debugger_LiveEndSlice();
 assert(live_error==error);
 if(error){assert(!Debugger_LiveOwnsStop(9));assert(!Debugger_LiveResume(9));assert(stopped);}
 else{assert(Debugger_LiveOwnsStop(9));assert(Debugger_LiveResume(9));assert(!stopped);}
}
int main(){
 reset();debugger_step_in_progress=true;
 auto nested=Debugger_Step(1);
 assert(nested.type==DebuggerStopType::Error && effect==0 && debugger_step_in_progress);
 reset();Debugger_LiveBeginSlice();clock_cost=2;
 auto p=Debugger_RunPhase(10,1,true,1,99);
 assert(!strcmp(p.reason,"wall_limit") && p.slices==1 && p.event.type==DebuggerStopType::Step);
 assert(effect==returns && returns<10);latch(p,false);
 reset();Debugger_LiveBeginSlice();install(0);
 p=Debugger_RunPhase(1,1,true,1,0);assert(!strcmp(p.reason,"target") && !p.slices && bp_hits==0 && p.event.instruction_count==0);latch(p,false);
 reset();Debugger_LiveBeginSlice();p=Debugger_RunPhase(1,1,true,1,1);
 assert(!strcmp(p.reason,"target") && p.slices==1 && p.event.type==DebuggerStopType::Timeout);latch(p,false);
 reset();Debugger_LiveBeginSlice();install(0,true);
 p=Debugger_RunPhase(10,1,true,1,9);assert(!strcmp(p.reason,"event") && p.slices==0 && bp_hits==1 && bp_ip==-1);latch(p,true);
 reset();Debugger_LiveBeginSlice();install(1,true);
 p=Debugger_RunPhase(10,1,true,1,1);assert(!strcmp(p.reason,"event") && p.slices==1 && bp_hits==1 && bp_ip==-1);latch(p,true);
 for(bool target:{false,true}){
 reset();Debugger_LiveBeginSlice();install(1);
 p=Debugger_RunPhase(1,1,target,1,1);
 assert(!strcmp(p.reason,target?"instruction_limit":"step") && p.event.type==DebuggerStopType::Breakpoint && p.slices==1);latch(p,true);
 reset();Debugger_LiveBeginSlice();callback_at=1;
 p=Debugger_RunPhase(1,1,target,1,9);
 assert(!strcmp(p.reason,"event") && p.slices==0 && p.event.instruction_count==0 && p.event.type==DebuggerStopType::ManualStop);latch(p,true);
 }
 reset();Debugger_LiveBeginSlice();callback_at=1;
 p=Debugger_RunPhase(10,1,true,1,9);assert(!strcmp(p.reason,"event") && p.slices==0 && p.event.instruction_count==0 && p.event.type==DebuggerStopType::ManualStop);latch(p,true);
 reset();install(0);auto repeat=Debugger_Step(2);assert(repeat.type==DebuggerStopType::Breakpoint && bp_hits==1);
 repeat=Debugger_Step(2);assert(repeat.type==DebuggerStopType::Breakpoint && bp_hits==2 && BPoints.size()==1);
 reset();Debugger_LiveBeginSlice();pending_at=1;
 p=Debugger_RunPhase(10,1,true,1,1);assert(!strcmp(p.reason,"event") && p.event.type==DebuggerStopType::Breakpoint);latch(p,true);
 reset();Debugger_LiveBeginSlice();throw_at=2;
 p=Debugger_RunPhase(10,1,true,1,9);assert(!strcmp(p.reason,"execution_error") && p.slices==1 && returns==1 && effect==2 && regs.ip==2 && p.event.type==DebuggerStopType::Error);latch(p,true);
 // Nonzero exits and callback returns stop before a second decoder slice,
 // even when a breakpoint or instruction limit would otherwise win.
 for(int result:{-1,27,999}) for(bool run:{false,true}) {
  reset();decoder_return=result;pending_at=1;
  auto e=run?Debugger_RunUntilEvent(10):Debugger_Step(10);
  assert(e.type==DebuggerStopType::Error && e.instruction_count==0 && effect==1 && DEBUG_ContinuationUnavailable());
  decoder_return=0;stopped=false;stopped=true; // genuine stop is not a reset
  assert(Debugger_Step(1).type==DebuggerStopType::Error && effect==1);
  assert(Debugger_RunUntilEvent(1).type==DebuggerStopType::Error && effect==1);
 }
 reset();throw_at=1;auto failure=Debugger_Step(2);
 assert(failure.type==DebuggerStopType::Error && !debugger_step_in_progress && effect==1);
 assert(DEBUG_ContinuationUnavailable());throw_at=0;
 auto denied=Debugger_RunUntilEvent(3);assert(denied.type==DebuggerStopType::Error && effect==1);
 denied=Debugger_Step(1);assert(denied.type==DebuggerStopType::Error && effect==1);
 reset();install(0,true);auto old=Debugger_RunUntilEvent(3);assert(old.type==DebuggerStopType::Breakpoint && bp_hits==1 && !debugger_step_in_progress);
 reset();owner.token=10;assert(!Debugger_LiveOwnsStop(9));assert(!Debugger_LiveResume(9));
 reset();live_stop_token=0;assert(!Debugger_LiveOwnsStop(9));assert(!Debugger_LiveResume(9));
 std::cout<<"OD-GAP-WALL/LATCH/REASON exact shared-loop and owner transition harness PASS\n";
}
'''
(w/'phase-loop.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-I'+str(root/'src/debug'),'-I'+str(root/'include'),str(w/'phase-loop.cpp'),'-o',str(w/'phase-loop')],check=True)
subprocess.run([str(w/'phase-loop')],check=True)
