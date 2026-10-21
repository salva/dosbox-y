"""Lua-controlled internal primitive fixture; NOT full-emulator Lua acceptance.
Extracts owning native step/result functions and fail-closed loop preambles.
No public control API or host key input; dependencies are explicit doubles.
"""
import os, pathlib, subprocess, runpy
root=pathlib.Path(__file__).resolve().parents[2]
ns=runpy.run_path(str(root/'tests/lua-live-control/phase-loop.py'))
f=ns['function']; owner=(root/'src/debug/debug.cpp').read_text()
cpp=ns['cpp']; cpp=cpp[:cpp.index('int main(){')]
cpp=cpp.replace('static bool execution_in_flight=false;\n', '')
cpp=cpp.replace('bool DEBUG_NativeExecutionInFlight(){return execution_in_flight;}',
                'bool DEBUG_NativeExecutionInFlight();')
# Production native step (renamed only to coexist with deterministic decoder).
native=f(owner,'int32_t DEBUG_Run(int32_t amount,bool quickexit) {').replace('DEBUG_Run(', 'NativeRun(',1)
dispatch=f(owner,'Bits DEBUG_DispatchNativeExecution(').replace('DEBUG_Run(', 'NativeRun(')
defer=f(owner,'bool DEBUG_DeferPredicateInstruction(')
facade=owner[owner.index('static NativeDebug::Execution native_execution;'):owner.index('bool DEBUG_DeferPredicateInstruction(')]
stop=f(owner,'Bitu DEBUG_EnableDebugger(void)')
agent=f(owner,'bool DEBUG_AgentStep(')
toggle=f(owner,'void DEBUG_Enable_Handler(bool pressed) {')
toggle=toggle[toggle.index('    if (debugging) {'):toggle.index('\n\tstatic bool showhelp=false;')]
adapter=(root/'src/agent/debugger/debugger_adapter.cpp').read_text()
agent_continue=f(adapter,'bool DebuggerAdapter::Continue(')
# Into and Over admission share the same real request path; StepOver itself is
# doubled here because guest disassembly/instrumentation is separate coverage.
interactive=owner[owner.index('\t\tcase KEY_F(11): { // trace into'):owner.index('        case 0x09:',owner.index('\t\tcase KEY_F(11): { // trace into'))]
interactive=interactive[interactive.index('\n')+1:interactive.rindex('            }')].replace('return 0;', 'return;').replace('break;', 'return;')
interactive_over=owner[owner.index('\t\tcase KEY_F(10): { // Step over inst'):owner.index('\t\tcase KEY_F(11): { // trace into')]
interactive_over=interactive_over[interactive_over.index('\n')+1:interactive_over.rindex('            }')].replace('return 0;', 'return;').replace('break;', 'return;')
interactive_run=owner[owner.index('\t\tcase KEY_F(5): { // Run Program'):owner.index('\t\tcase KEY_F(8):',owner.index('\t\tcase KEY_F(5): { // Run Program'))]
interactive_run=interactive_run[interactive_run.index('\n')+1:interactive_run.rindex('            }')]
# Loop preambles: exact source guards, before any rest-of-loop dependencies.
def guard(source,signature):
 body=f(source,signature)
 start=body.index('    if (DEBUG_ContinuationUnavailable())')
 brace=body.index('{',start);end=body.index('\n    }',brace)+6
 return body[start:end]
normal=guard((root/'src/dosbox.cpp').read_text(),'static Bitu Normal_Loop(void)')
debug=guard(owner,'Bitu DEBUG_Loop(void) {')
cpp=cpp.replace('static void reset(){', 'static void ResetNativeOwner();\nstatic void reset(){ ResetNativeOwner();')
cpp='static unsigned native_temp_cleared=0;\n'+cpp
cpp=cpp.replace('static void DeactivateBreakpoints(){}', 'static void DeleteSession(uint64_t){} static CBreakpoint* AddBreakpoint(unsigned,unsigned,bool){static CBreakpoint bp;return &bp;} static bool DeleteInternalTemporaryById(uint64_t id,bool*){assert(id==1);++native_temp_cleared;return true;} static void ActivateBreakpoints(){} static void DeactivateBreakpoints(){}')
cpp+=r'''
#include <lua.hpp>
#include "native_debug_execution.h"
#include "native_slice_observer.h"
using Bits=int;
#define GCC_UNLIKELY(x) (x)
#define SegValue(x) (x)
static unsigned reg_ax=0,reg_bx=0,reg_cx=0,reg_dx=0;
static bool skipFirstInstruction=false;
static int CPU_CycleLeft=0,CPU_Cycles=0,native_calls=0,handled=0,loop_effects=0,host_pumps=0;
static bool throw_native=false, change_core=false;
static unsigned observed_before=0,observed_after=0;
static void observe(void *,bool before) noexcept {if(before)++observed_before;else ++observed_after;}
void DEBUG_NativeDecoderEntered();
static bool dosbox_allow_nonrecursive_page_fault=true;
static int alternate_decoder(){return 0;}
Bits DEBUG_NullCPUCore(){return 0;}
static int decoder();
static int (*cpudecoder)()=decoder;
static int decoder(){assert(dosbox_allow_nonrecursive_page_fault);++native_calls;if(change_core)cpudecoder=alternate_decoder;if(throw_native)throw 77;return 27;}
static void SetCodeWinStart(){}
static constexpr int CB_MAX=100;
static unsigned int last_callback=9;
bool DEBUG_NativeExecutionInFlight();
Bits DEBUG_DispatchNativeExecution();
bool DEBUG_ResumeNativeExecution(NativeDebug::Frontend,bool,bool,NativeDebug::Attachment);
bool DEBUG_ReleaseNativeExecutionResult(NativeDebug::Attachment,uint64_t);
static int handler(){assert(DEBUG_NativeExecutionInFlight());
 assert(DEBUG_DispatchNativeExecution()==0);
 assert(DEBUG_NativeExecutionInFlight()); // nested return cannot retire outer grant
 const auto calls=native_calls;
 const auto denied=Debugger_Step(1);
 assert(denied.type==DebuggerStopType::Error && native_calls==calls);
 assert(last_callback==27 && !dosbox_allow_nonrecursive_page_fault);++handled;return 0;}
static int throwing_handler(){assert(last_callback==28 && !dosbox_allow_nonrecursive_page_fault);throw 91;}
static int (*CallBack_Handlers[CB_MAX])();static bool mustCompleteInstruction=false;
static void DEBUG_DrawScreen(){}
static bool inhibit_int_breakpoint=false;
static void E_Exit(const char *){throw 99;}
MachineService::Denial DOSBOX_MachineServiceAdmission(){return MachineService::Denial::None;}
MachineService::Denial DOSBOX_MachineContextAdmission(){return MachineService::Denial::None;}
static void GFX_Events(){++host_pumps;}
static void SDL_Delay(int){}
static int cleared_breakpoint=0,register_updates=0;
static void DEBUG_AgentClearLastBreakpoint(){++cleared_breakpoint;}
static void DrawRegistersUpdateOld(){++register_updates;}
static bool DEBUG_HaltOnRetrace=false,logBuffSuppressConsole=false,logBuffSuppressConsoleNeedUpdate=false,is_paused=false;
static bool break_sysenter=false,break_sysexit=false;
static bool Clear_SYSENTER_Debug(){break_sysenter=false;break_sysexit=false;return true;}
static void DrawCode(){} static void DrawInput(){}
static void DEBUG_RefreshPage(int){} static void GFX_SetTitle(int,int,int,bool){}
struct Menu;struct MenuItem {MenuItem &check(bool){return *this;} void refresh_item(Menu&){}};
struct Menu {MenuItem item;MenuItem &get_item(const char*){return item;}} mainMenu;
static Bitu DEBUG_Loop(){return 0;}
static void ControlServer_RetireDeparture(){}
static NativeDebug::Attachment instrumentation_attachment;
static NativeDebug::Attachment command_attachment;
#include <list>
static int search_destroyed=0,variables=0,input_length=0;
struct MEMFinder {~MEMFinder(){++search_destroyed;}};
static MEMFinder *MEMFINDInstance=nullptr;
struct CDebugVar {static void DeleteAll(){variables=0;}};
static std::list<std::string> histBuff;
static auto histBuffPos=histBuff.end();
static void ClearInputLine(){input_length=0;}
static bool logHeavy=false,zeroProtect=false;
static unsigned logCount=0;
static char logInst[32];
''' + f(owner,'static void DEBUG_CleanupSessionInstrumentation() {') + r'''
static NativeDebug::Attachment DEBUG_CommandSession();
#include <chrono>
static double PIC_FullIndex(){return 0;}
static uint64_t native_execution_breakpoint=0;
static bool over_continues=false;
static int interrupt_calls=0;
static void CPU_HW_Interrupt(uint8_t){++interrupt_calls;}
static bool StepOver(){if(over_continues)debugging=false;return over_continues;}
static int ui_stop_calls=0;
static void DEBUG_Enable_Handler(bool){++ui_stop_calls;}
static void DEBUG_ShowMsg(const char *){}
#define C_DEBUG 1
#define C_HEAVY_DEBUG 1
#include <fstream>
#include <filesystem>
#include <iomanip>
using std::hex;using std::noshowbase;using std::setfill;using std::uppercase;
static std::ofstream cpuLogFile;
static int cpuLogType=0,cpuLogCounter=0;
static bool cpuLog=false;
struct DebuggerAdapter {
 bool RequireAvailable(std::string *)const{return true;}
 bool Continue(std::string *)const;
};
static bool RequireEmulationThread(std::string *){return true;}
'''+f((root/'src/dosbox.cpp').read_text(),'Bits DOSBOX_DispatchDecoder(')+'\n'+f((root/'src/dosbox.cpp').read_text(),'Bitu DOSBOX_DispatchCallback(')+'\n'+native+'\n'+facade+'\nstatic void ResetNativeOwner(){native_execution=NativeDebug::Execution{};}\n'+defer+'\n'+dispatch+'\n'+stop+'\n'+agent+'\n'+agent_continue+'\nstatic void InteractiveToggle(){\n'+toggle+'\n}\nstatic bool warn_dynamic=false;\nstatic bool CPU_IsDynamicCore(){return false;}\nstatic void DEBUG_WarnDynamic(){}\nstatic void InteractiveStep(){\n'+interactive+'\n}\nstatic void InteractiveOver(){\n'+interactive_over+'\n}\nstatic Bitu InteractiveRun(){\n'+interactive_run+'\n}\nstatic Bitu NormalProbe(){\n'+normal+'\n++loop_effects;return 0;}\nstatic Bitu DebugProbe(){\n'+debug+r'''
++loop_effects;return 0;}
static int attempt(lua_State *L){
 const auto ip=regs.ip;const auto count=effect;
 assert(NativeRun(1,true)==0); // manual trace
 assert(NativeRun(10,false)==0); // native stepping/continue tail
 CallBack_Handlers[27]=handler;
 NormalProbe();DebugProbe();
 assert(!native_calls && !handled && !loop_effects && host_pumps==2);
 assert(regs.ip==ip && effect==count);
 lua_pushboolean(L,true);return 1;
}
int main(){
 // Parser authority is an explicit ingress attachment, never auto-Interactive.
 assert(!DEBUG_CommandSession().serial);
 const auto parser_owner=DEBUG_AttachNativeExecution(NativeDebug::Frontend::Bridge,91);
 command_attachment=parser_owner;
 assert(DEBUG_CommandSession().serial==parser_owner.serial);
 command_attachment={};
 assert(!DEBUG_CommandSession().serial);
 break_sysenter=break_sysexit=DEBUG_HaltOnRetrace=true;
 assert(!DEBUG_DetachNativeExecution(NativeDebug::Attachment{UINT64_MAX}));
 assert(break_sysenter && break_sysexit && DEBUG_HaltOnRetrace);
 assert(DEBUG_DetachNativeExecution(parser_owner));
 assert(!break_sysenter && !break_sysexit && !DEBUG_HaltOnRetrace);
 {
  // Each independent ceiling ends a grant, including zero-decoder waits.
  for (int ceiling=0;ceiling<3;++ceiling) {
   NativeDebug::Execution owner;
   auto h=owner.context(1);auto a=owner.attach(NativeDebug::Frontend::Interactive);
   NativeDebug::Request r;r.expected=h;r.attachment=a;
   r.decoder_limit=2;r.wall_ms_limit=10;r.virtual_ms_limit=5;
   assert(owner.enqueue(r,h,true)==NativeDebug::Admission::Accepted);
   NativeDebug::Request active;assert(owner.activate(1,active));
   owner.startBudget(100,200);
   assert(!owner.budgetExpired(109,204));
   if(ceiling==0){owner.decoderEntered();owner.decoderEntered();}
   assert(owner.budgetExpired(ceiling==1?110:109,ceiling==2?205:204));
   // Observed expiry cannot renew permission on a later clock sample.
   assert(owner.budgetExpired(100,200));
   owner.settle(owner.decoderCalls(),false);
   auto result=owner.result(a);
   assert(result && result->budget_exhausted && !result->failed);
   assert(result->decoder_calls==(ceiling==0?2u:0u));
   assert(owner.detach(a) && owner.canEnqueue());
  }
 }
 // Closing Pending while another resource delays detach must never activate.
 {
  NativeDebug::Execution owner;
  auto a=owner.attach(NativeDebug::Frontend::Bridge,17);
  auto context=owner.context(1);
  NativeDebug::Request request;request.frontend=NativeDebug::Frontend::Bridge;
  request.attachment=a;request.expected=context;
  assert(owner.enqueue(request,context,true)==NativeDebug::Admission::Accepted);
  assert(owner.close(a));
  NativeDebug::Request active;
  assert(!owner.activate(1,active) && owner.decoderCalls()==0);
  assert(!owner.attach(NativeDebug::Frontend::Interactive).serial);
  assert(owner.detach(a));
  assert(owner.attach(NativeDebug::Frontend::Interactive).serial);
 }
 assert(NativeExecution::slice_observer().bind(observe,nullptr));
 throw_native=true;dosbox_allow_nonrecursive_page_fault=false;
 try {DOSBOX_DispatchDecoder();assert(false);}catch(int x){assert(x==77);}
 assert(!dosbox_allow_nonrecursive_page_fault && observed_before==1 && observed_after==1);
 throw_native=false;native_calls=0;dosbox_allow_nonrecursive_page_fault=true;
 CallBack_Handlers[28]=throwing_handler;
 try { DOSBOX_DispatchCallback(28);assert(false); } catch(int x){assert(x==91);}
 assert(last_callback==9 && dosbox_allow_nonrecursive_page_fault);
 try { DOSBOX_DispatchCallback(CB_MAX);assert(false); } catch(int x){assert(x==99);}
 assert(last_callback==9 && dosbox_allow_nonrecursive_page_fault);
 {
  NativeDebug::Execution connection_owner;
  const auto first=connection_owner.attach(NativeDebug::Frontend::Bridge,41);
  assert(first.serial && connection_owner.attach(NativeDebug::Frontend::Bridge,41).serial==first.serial);
  assert(!connection_owner.attach(NativeDebug::Frontend::Bridge,42).serial);
  assert(connection_owner.detach(first));
  const auto second=connection_owner.attach(NativeDebug::Frontend::Bridge,42);
  assert(second.serial && second.serial!=first.serial && !connection_owner.detach(first));
  NativeDebug::Execution owner;
  auto h=owner.context(1);
  auto a=owner.attach(NativeDebug::Frontend::Interactive);
  assert(!owner.attach(NativeDebug::Frontend::Agent).serial);
  NativeDebug::Request r;r.expected=h;r.attachment={UINT64_MAX};
  assert(owner.enqueue(r,h,true)==NativeDebug::Admission::UnsafeContext);
  r.attachment=a;
  assert(owner.enqueue(r,h,true)==NativeDebug::Admission::Accepted);
  assert(owner.detach(a) && owner.decoderCalls()==0);
  a=owner.attach(NativeDebug::Frontend::Interactive);r.attachment=a;
  h=owner.context(2);r.expected=h;
  assert(owner.enqueue(r,h,true)==NativeDebug::Admission::Accepted);
  NativeDebug::Request active;assert(owner.activate(2,active));
  owner.decoderEntered();
  assert(!owner.detach(a));
  assert(!owner.attach(NativeDebug::Frontend::Agent).serial);
  owner.settle(owner.decoderCalls(),false);
  const auto result=owner.result(a);
  assert(result && result->failed && result->decoder_calls==1);
  assert(owner.release(a,result->operation));
  assert(!owner.attach(NativeDebug::Frontend::Agent).serial);
  assert(owner.detach(a));
  const auto b=owner.attach(NativeDebug::Frontend::Agent);
  assert(b.serial && b.serial!=a.serial && !owner.admits(a));
  assert(owner.detach(b));
 }
 reset();debugging=true;debug_running=false;CallBack_Handlers[27]=handler;
 NativeDebug::Request retained;retained.frontend=NativeDebug::Frontend::Bridge;
 retained.attachment=DEBUG_AttachNativeExecution(retained.frontend,0);
 retained.expected=DEBUG_NativeExecutionContext();
 assert(DEBUG_RequestNativeExecution(retained)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0);
 const auto retained_operation=DEBUG_NativeExecutionResult(retained.attachment)->operation;
 assert(DEBUG_ReleaseNativeExecutionResult(retained.attachment,retained_operation));
 assert(!DEBUG_AttachNativeExecution(NativeDebug::Frontend::Agent,0).serial);
 logHeavy=true;zeroProtect=true;logCount=9;memset(logInst,7,sizeof(logInst));
 MEMFINDInstance=new MEMFinder;variables=2;input_length=8;
 histBuff.emplace_back("RUN");histBuffPos=histBuff.begin();
 assert(DEBUG_DetachNativeExecution(retained.attachment));
 assert(!MEMFINDInstance && search_destroyed==1 && !variables && !input_length);
 assert(histBuff.empty() && histBuffPos==histBuff.end());
 assert(!logHeavy && !zeroProtect && !logCount);
 for (auto byte:logInst) assert(!byte);
 reset();native_calls=0;handled=0;debugging=true;
 {
  NativeDebug::Request irq;irq.frontend=NativeDebug::Frontend::Lua;irq.retain_result=true;
  irq.attachment=DEBUG_AttachNativeExecution(irq.frontend,0);irq.expected=DEBUG_NativeExecutionContext();
  irq.action=NativeDebug::Request::Action::TraceInterrupt;irq.interrupt=9;
  assert(DEBUG_RequestNativeExecution(irq)==NativeDebug::Admission::Accepted);
  assert(!interrupt_calls && !native_calls);
  DEBUG_DispatchNativeExecution();
  assert(interrupt_calls==1 && !native_calls);
  const auto *r=DEBUG_NativeExecutionResult(irq.attachment);
  assert(r && !r->failed && r->decoder_calls==0);
  assert(DEBUG_ReleaseNativeExecutionResult(irq.attachment,r->operation));
  irq.attachment=DEBUG_AttachNativeExecution(irq.frontend,0);irq.expected=DEBUG_NativeExecutionContext();irq.resume=true;
  irq.action=NativeDebug::Request::Action::RunInterrupt;
  assert(DEBUG_RequestNativeExecution(irq)==NativeDebug::Admission::Accepted);
  assert(interrupt_calls==1 && !native_calls);
  const auto cleared_before=native_temp_cleared;
  DEBUG_DispatchNativeExecution();
  assert(interrupt_calls==2 && native_calls==1 && DEBUG_NativeExecutionInFlight());
  assert(native_execution_breakpoint==1 && native_temp_cleared==cleared_before);
  assert(!DEBUG_NativeExecutionResult(irq.attachment));
  assert(DEBUG_EnableDebugger()==0);
  DEBUG_DispatchNativeExecution();
  r=DEBUG_NativeExecutionResult(irq.attachment);
  assert(r && !r->failed);
  assert(!native_execution_breakpoint && native_temp_cleared==cleared_before+1);
  assert(DEBUG_ReleaseNativeExecutionResult(irq.attachment,r->operation));
  assert(DEBUG_DetachNativeExecution(irq.attachment));
  native_calls=0;handled=0;
 }
 // Transport-facing claims preserve exact attachment/checkpoint identity and
 // refuse without touching UI or guest execution on every admission failure.
 {
  const auto attachment=DEBUG_AttachNativeExecution(NativeDebug::Frontend::Bridge,0);
  assert(attachment.serial);
  const auto checkpoint=DEBUG_NativeExecutionContext();
  auto stale_checkpoint=checkpoint;++stale_checkpoint.checkpoint;
  NativeDebug::Request stale;stale.frontend=NativeDebug::Frontend::Bridge;
  stale.attachment=attachment;stale.expected=stale_checkpoint;
  assert(DEBUG_RequestNativeExecution(stale)==NativeDebug::Admission::StaleContext);
  assert(!DEBUG_AdmitNativeEffect(NativeDebug::Attachment{UINT64_MAX}));
  debug_running=true;
  assert(!DEBUG_AdmitNativeEffect(attachment));
  debug_running=false;
  assert(DEBUG_AdmitNativeEffect(attachment));
  assert(DEBUG_ResumeNativeExecution(NativeDebug::Frontend::Bridge,false,true,attachment));
  assert(!native_calls && !DEBUG_HaltOnRetrace && debugging && !debug_running && native_execution.state()==NativeDebug::State::Pending);
  assert(DEBUG_DetachNativeExecution(attachment));
  assert(!DEBUG_HaltOnRetrace && debugging && !debug_running);
  DEBUG_HaltOnRetrace=false;debugging=true;debug_running=false;
 }
 InteractiveToggle();assert(DEBUG_NativeExecutionInFlight() && !native_calls);
 const auto toggle_attachment=DEBUG_AttachNativeExecution(NativeDebug::Frontend::Interactive,0);
 InteractiveToggle();assert(DEBUG_AttachNativeExecution(NativeDebug::Frontend::Interactive,0).serial==toggle_attachment.serial);
 assert(!native_calls && native_execution.state()==NativeDebug::State::Pending);
 assert(DEBUG_DetachNativeExecution(DEBUG_AttachNativeExecution(NativeDebug::Frontend::Interactive,0)));
 reset();native_calls=0;handled=0;CallBack_Handlers[27]=handler;
 // A rejected admission must not drop an already-held control claim.
 auto held_context=DEBUG_NativeExecutionContext();
 auto held_attachment=native_execution.attach(NativeDebug::Frontend::Agent);
 assert(held_attachment.serial);
 NativeDebug::Request invalid;invalid.frontend=NativeDebug::Frontend::Agent;
 invalid.attachment=held_attachment;
 invalid.expected=held_context;invalid.cycle_budget=0;
 assert(DEBUG_RequestNativeExecution(invalid)==NativeDebug::Admission::Capacity);
 assert(native_execution.admits(held_attachment));
 NativeDebug::Request forged;
 forged.frontend=NativeDebug::Frontend::Agent;
 forged.expected=DEBUG_NativeExecutionContext();forged.attachment={UINT64_MAX};
 assert(DEBUG_RequestNativeExecution(forged)==NativeDebug::Admission::UnsafeContext);
 forged.attachment=held_attachment;
 assert(DEBUG_RequestNativeExecution(forged)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DetachNativeExecution(held_attachment));
 // Actual F5 handler: no projection/decoder work before dispatcher activation.
 assert(InteractiveRun()==0);
 assert(debugging && !debug_running && !native_calls);
 assert(InteractiveRun()==0 && debugging && !native_calls); // busy refusal
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==1);
 assert(!debugging && native_execution.state()==NativeDebug::State::Active);
 debugging=true;debug_running=false;
 assert(DEBUG_DispatchNativeExecution()==0 && native_execution.canEnqueue());
 assert(DEBUG_DetachNativeExecution(DEBUG_AttachNativeExecution(NativeDebug::Frontend::Interactive,0)));
 native_calls=0;handled=0;
 assert(!DEBUG_ResumeNativeExecution(NativeDebug::Frontend::Agent,false,true,{}));
 assert(DEBUG_ResumeNativeExecution(NativeDebug::Frontend::Agent,false,true,DEBUG_AttachNativeExecution(NativeDebug::Frontend::Agent,0)));
 assert(!DEBUG_HaltOnRetrace && !native_calls && debugging && !debug_running);
 DebuggerAdapter adapter;std::string continue_error;
 const int before_rejected_continue=cleared_breakpoint;
 assert(!adapter.Continue(&continue_error));
 assert(cleared_breakpoint==before_rejected_continue && !native_calls);
 debugging=true;
 DEBUG_HaltOnRetrace=false;
 assert(!DEBUG_ResumeNativeExecution(NativeDebug::Frontend::Bridge,false,true,DEBUG_AttachNativeExecution(NativeDebug::Frontend::Bridge,0)));
 assert(!DEBUG_HaltOnRetrace && !native_calls);
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==1 && handled==1);
 assert(DEBUG_HaltOnRetrace);
 assert(native_execution.state()==NativeDebug::State::Active);
 debugging=true;debug_running=false;
 assert(DEBUG_DispatchNativeExecution()==0 && native_execution.canEnqueue());
 assert(adapter.Continue(&continue_error));
 assert(cleared_breakpoint==before_rejected_continue+1 && native_calls==1);
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==2);
 assert(native_execution.state()==NativeDebug::State::Active);
 // Another real shared decoder boundary remains owned by the same grant.
 DOSBOX_DispatchDecoder();assert(native_execution.decoderCalls()==2);
 debugging=true;debug_running=false;
 assert(DEBUG_DispatchNativeExecution()==0 && native_execution.canEnqueue());
 reset();debugging=true;debug_running=false;handled=0;native_calls=0;CallBack_Handlers[27]=handler;
 for (bool watch : {false,true}) {
  reset();debugging=true;debug_running=false;handled=0;native_calls=0;CallBack_Handlers[27]=handler;
  NativeDebug::Request bounded;bounded.frontend=NativeDebug::Frontend::Bridge;
  bounded.watch=watch;
  bounded.attachment=DEBUG_AttachNativeExecution(bounded.frontend,0);bounded.expected=DEBUG_NativeExecutionContext();bounded.resume=false;bounded.decoder_limit=1;
  assert(DEBUG_RequestNativeExecution(bounded)==NativeDebug::Admission::Accepted);
  assert(DEBUG_DispatchNativeExecution()==0);
  const auto *budget=DEBUG_NativeExecutionResult(bounded.attachment);
  assert(budget && budget->budget_exhausted && !budget->failed && budget->decoder_calls==1);
  assert(debugging && !debug_running && handled==1 && native_calls==1);
  assert(DEBUG_ReleaseNativeExecutionResult(bounded.attachment,budget->operation));
  assert(DEBUG_DetachNativeExecution(bounded.attachment));
 }
 reset();debugging=true;debug_running=false;handled=0;native_calls=0;CallBack_Handlers[27]=handler;
 assert(DEBUG_DispatchNativeExecution()==0 && !handled);
 assert(DEBUG_DeferPredicateInstruction() && !native_calls);
 assert(!DEBUG_DeferPredicateInstruction());
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==1 && handled==1);
 assert(!inhibit_int_breakpoint);
 assert(DEBUG_DetachNativeExecution(DEBUG_AttachNativeExecution(NativeDebug::Frontend::Predicate,0)));
 auto before=native_calls;
 InteractiveStep();
 assert(native_calls==before && native_execution.state()==NativeDebug::State::Pending);
 bool continued=false;
 const int prior_clear=cleared_breakpoint,prior_update=register_updates;
 exitLoop=true;
 InteractiveStep(); // refused F11 cannot clear a held exit or redraw registers
 InteractiveOver(); // same effect-free refusal for F10
 assert(exitLoop && cleared_breakpoint==prior_clear && register_updates==prior_update);
 assert(!DEBUG_AgentStep(false,&continued)); // same slot, no second owner
 assert(exitLoop && cleared_breakpoint==prior_clear && register_updates==prior_update);
 assert(!DEBUG_AgentStep(true,&continued));
 assert(exitLoop && cleared_breakpoint==prior_clear && register_updates==prior_update);
 assert(native_calls==before);
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==before+1);
 assert(DEBUG_DetachNativeExecution(DEBUG_AttachNativeExecution(NativeDebug::Frontend::Interactive,0)));
 auto old=DEBUG_NativeExecutionContext();
 assert(DEBUG_AgentStep(false,&continued) && continued);
 assert(native_calls==before+1);
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==before+2);
 assert(DEBUG_DetachNativeExecution(DEBUG_AttachNativeExecution(NativeDebug::Frontend::Agent,0)));
 NativeDebug::Request stale;stale.expected=old;
 assert(DEBUG_RequestNativeExecution(stale)==NativeDebug::Admission::StaleContext);
 assert(native_calls==before+2);
 NativeDebug::Request bridge;bridge.frontend=NativeDebug::Frontend::Bridge;
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 assert(native_calls==before+2);
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==before+3);
 auto terminal=DEBUG_NativeExecutionResult(bridge.attachment);
 assert(terminal && terminal->decoder_calls==1);
 const auto operation=terminal->operation;
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Capacity);
 assert(!DEBUG_ReleaseNativeExecutionResult(NativeDebug::Attachment{UINT64_MAX},operation));
 assert(DEBUG_ReleaseNativeExecutionResult(bridge.attachment,operation));
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 auto stopped_calls=native_calls;
 assert(DEBUG_DetachNativeExecution(bridge.attachment));
 assert(!DEBUG_NativeExecutionResult(bridge.attachment));
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==stopped_calls);
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==stopped_calls+1);
 // Already-terminal teardown also retires the result and claim, no ack needed.
 assert(DEBUG_DetachNativeExecution(bridge.attachment));
 assert(!DEBUG_NativeExecutionResult(bridge.attachment));
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();bridge.watch=true;bridge.resume=true;
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 throw_native=change_core=true;
 try { DEBUG_DispatchNativeExecution(); assert(false); } catch (int error) { assert(error==77); }
 assert(cpudecoder==decoder && !inhibit_int_breakpoint && !mustCompleteInstruction);
 terminal=DEBUG_NativeExecutionResult(bridge.attachment);
 assert(terminal && terminal->failed && terminal->decoder_calls==1);
 assert(DEBUG_ReleaseNativeExecutionResult(bridge.attachment,terminal->operation));
 throw_native=change_core=false;
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();bridge.watch=false;bridge.resume=true;
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 cpudecoder=DEBUG_NullCPUCore;
 assert(DEBUG_DispatchNativeExecution()==-1);
 terminal=DEBUG_NativeExecutionResult(bridge.attachment);
 assert(terminal && terminal->failed && terminal->decoder_calls==1);
 assert(DEBUG_ReleaseNativeExecutionResult(bridge.attachment,terminal->operation));
 cpudecoder=decoder;
 debugging=true;debug_running=false;
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();bridge.watch=false;bridge.resume=true;
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0 && DEBUG_NativeExecutionInFlight());
 debugging=false;debug_running=false;
 assert(!DEBUG_DetachNativeExecution(NativeDebug::Attachment{UINT64_MAX}));
 assert(!debugging && DEBUG_NativeExecutionInFlight());
 CPU_Cycles=3;const auto cycles_before_detach=CPU_CycleLeft;
 const auto exact_bridge=bridge.attachment;
 assert(exact_bridge.serial);
 assert(!DEBUG_DetachNativeExecution(NativeDebug::Attachment{UINT64_MAX}));
 assert(CPU_Cycles==3 && !debugging);
 break_sysenter=break_sysexit=DEBUG_HaltOnRetrace=true;
 assert(!DEBUG_DetachNativeExecution(exact_bridge));
 assert(break_sysenter && break_sysexit && DEBUG_HaltOnRetrace);
 assert(debugging && !debug_running && CPU_Cycles==0 && CPU_CycleLeft==cycles_before_detach+3);
 assert(DEBUG_NativeExecutionInFlight());
 const auto decoder_calls_before_detach=native_calls;
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==decoder_calls_before_detach);
 assert(!DEBUG_NativeExecutionInFlight());
 terminal=DEBUG_NativeExecutionResult(exact_bridge);
 assert(terminal && terminal->failed);
 assert(DEBUG_DetachNativeExecution(bridge.attachment));
 assert(!break_sysenter && !break_sysexit && !DEBUG_HaltOnRetrace);
 assert(!DEBUG_NativeExecutionResult(bridge.attachment));
 // BREAK/pause publishes held without the UI toggle or another decoder entry.
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();bridge.resume=true;
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0 && DEBUG_NativeExecutionInFlight());
 const auto calls_before_pause=native_calls;CPU_Cycles=4;
 const auto cycle_left_before_pause=CPU_CycleLeft;
 assert(DEBUG_EnableDebugger()==0 && ui_stop_calls==0);
 assert(debugging && !debug_running && exitLoop && CPU_Cycles==0 && CPU_CycleLeft==cycle_left_before_pause+4);
 // A nested invocation's return seam must leave this held ancestor grant
 // untouched even though the initial dispatcher frame is no longer active.
 const auto granting_owner=owner;
 ++owner.token;
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==calls_before_pause);
 assert(native_execution.state()==NativeDebug::State::Active);
 assert(!DEBUG_NativeExecutionResult(bridge.attachment));
 owner=granting_owner;
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==calls_before_pause);
 terminal=DEBUG_NativeExecutionResult(bridge.attachment);
 assert(terminal && !terminal->failed);
 assert(DEBUG_ReleaseNativeExecutionResult(bridge.attachment,terminal->operation));
 assert(DEBUG_DetachNativeExecution(bridge.attachment));
 debugging=true;debug_running=false;over_continues=true;
 NativeDebug::Request over;over.frontend=NativeDebug::Frontend::Agent;
 over.attachment=DEBUG_AttachNativeExecution(over.frontend,0);over.expected=DEBUG_NativeExecutionContext();over.over=true;
 assert(DEBUG_RequestNativeExecution(over)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0);
 assert(native_execution.state()==NativeDebug::State::Active && native_execution.activeRequest()->resume);
 assert(!DEBUG_AgentStep(false,&continued));
 DOSBOX_DispatchDecoder();debugging=true;
 assert(DEBUG_DispatchNativeExecution()==0 && native_execution.canEnqueue());
 over_continues=false;
 assert(DEBUG_DetachNativeExecution(over.attachment));
 // Continuation loss after guest work retains its decoder-entry accounting.
 debugging=true;debug_running=false;
 bridge.attachment=DEBUG_AttachNativeExecution(bridge.frontend,0);bridge.expected=DEBUG_NativeExecutionContext();bridge.over=false;bridge.resume=true;
 assert(DEBUG_RequestNativeExecution(bridge)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0);
 DOSBOX_DispatchDecoder();
 const auto calls_before_loss=native_execution.decoderCalls();
 debugging=true;debug_running=false;
 continuation_unavailable=true;
 try { DEBUG_DispatchNativeExecution();assert(false); } catch (...) {}
 terminal=DEBUG_NativeExecutionResult(bridge.attachment);
 assert(terminal && terminal->failed && terminal->decoder_calls==calls_before_loss && calls_before_loss>=2);
 assert(DEBUG_ReleaseNativeExecutionResult(bridge.attachment,terminal->operation));
 continuation_unavailable=false;
 assert(DEBUG_DetachNativeExecution(bridge.attachment));
 NativeDebug::Request run;run.frontend=NativeDebug::Frontend::Interactive;
 auto run_attachment=DEBUG_AttachNativeExecution(run.frontend,0);
 run.attachment=run_attachment;run.expected=DEBUG_NativeExecutionContext();run.resume=true;
 assert(DEBUG_RequestNativeExecution(run)==NativeDebug::Admission::Accepted);
 DEBUG_DispatchNativeExecution();
 assert(!native_execution.budgetExpired(UINT64_MAX/2,1e12));
 debugging=true;debug_running=false;DEBUG_DispatchNativeExecution();
 assert(DEBUG_DetachNativeExecution(run_attachment));
 // Heavy log admission has no file/projection effect before activation.
 debugging=true;debug_running=false;
 NativeDebug::Request log;log.expected=DEBUG_NativeExecutionContext();
 log.log=true;log.log_type=2;log.log_count=3;log.resume=true;
 assert(!cpuLog && !cpuLogFile.is_open());
 log.attachment=DEBUG_AttachNativeExecution(log.frontend,0);
 assert(DEBUG_RequestNativeExecution(log)==NativeDebug::Admission::Accepted);
 assert(!cpuLog && !cpuLogFile.is_open() && debugging);
 assert(DEBUG_DispatchNativeExecution()==0 && DEBUG_NativeExecutionInFlight());
 assert(cpuLog && cpuLogFile.is_open() && cpuLogType==2 && cpuLogCounter==3 && !debugging);
 debugging=true;debug_running=false;
 assert(DEBUG_DispatchNativeExecution()==0 && native_execution.canEnqueue());
 assert(!cpuLog && !cpuLogFile.is_open() && cpuLogCounter==0);
 // Failed host-file open settles without a decoder entry or guest resume.
 std::remove("LOGCPU.TXT");
 std::filesystem::create_directory("LOGCPU.TXT");
 log.expected=DEBUG_NativeExecutionContext();
 log.attachment=DEBUG_AttachNativeExecution(log.frontend,0);
 assert(DEBUG_RequestNativeExecution(log)==NativeDebug::Admission::Accepted);
 const auto before_log_failure=native_calls;
 assert(DEBUG_DispatchNativeExecution()==0 && native_execution.canEnqueue());
 assert(native_calls==before_log_failure && debugging && !cpuLog);
 cpuLogFile.clear();
 assert(DEBUG_DetachNativeExecution(DEBUG_AttachNativeExecution(NativeDebug::Frontend::Interactive,0)));
 log.frontend=NativeDebug::Frontend::Bridge;log.expected=DEBUG_NativeExecutionContext();
 log.attachment=DEBUG_AttachNativeExecution(log.frontend,0);
 assert(DEBUG_RequestNativeExecution(log)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0);
 terminal=DEBUG_NativeExecutionResult(log.attachment);
 assert(terminal && terminal->failed && terminal->decoder_calls==0 && debugging);
 assert(DEBUG_ReleaseNativeExecutionResult(log.attachment,terminal->operation));
 cpuLogFile.clear();
 std::filesystem::remove("LOGCPU.TXT");
 // Continuation denial closes instrumentation before publishing failure.
 log.expected=DEBUG_NativeExecutionContext();log.frontend=NativeDebug::Frontend::Bridge;
 log.attachment=DEBUG_AttachNativeExecution(log.frontend,0);
 assert(DEBUG_RequestNativeExecution(log)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0 && cpuLog && cpuLogFile.is_open());
 debugging=true;debug_running=false;continuation_unavailable=true;
 try {DEBUG_DispatchNativeExecution();assert(false);} catch (...) {}
 terminal=DEBUG_NativeExecutionResult(log.attachment);
 assert(terminal && terminal->failed && !cpuLog && !cpuLogFile.is_open());
 assert(DEBUG_ReleaseNativeExecutionResult(log.attachment,terminal->operation));
 continuation_unavailable=false;
 // Attachment loss is a failed terminal, not an ordinary successful stop.
 log.expected=DEBUG_NativeExecutionContext();log.frontend=NativeDebug::Frontend::Bridge;
 log.attachment=DEBUG_AttachNativeExecution(log.frontend,0);
 assert(DEBUG_RequestNativeExecution(log)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0 && cpuLog && cpuLogFile.is_open());
 const auto log_attachment=log.attachment;
 assert(!DEBUG_DetachNativeExecution(log_attachment));
 const auto calls_at_log_loss=native_calls;
 assert(DEBUG_DispatchNativeExecution()==0 && native_calls==calls_at_log_loss);
 terminal=DEBUG_NativeExecutionResult(log_attachment);
 assert(terminal && terminal->failed && !cpuLog && !cpuLogFile.is_open());
 assert(DEBUG_DetachNativeExecution(log_attachment) && native_execution.canEnqueue());
 // Exact invocation loss closes owned instrumentation before settling.
 log.expected=DEBUG_NativeExecutionContext();log.frontend=NativeDebug::Frontend::Interactive;
 log.attachment=DEBUG_AttachNativeExecution(log.frontend,0);
 assert(DEBUG_RequestNativeExecution(log)==NativeDebug::Admission::Accepted);
 assert(DEBUG_DispatchNativeExecution()==0 && cpuLog && cpuLogFile.is_open());
 DEBUG_ExecutionOwnerDeparting(log.expected.invocation+1);
 assert(cpuLog && DEBUG_NativeExecutionInFlight());
 DEBUG_ExecutionOwnerDeparting(log.expected.invocation);
 assert(!cpuLog && !cpuLogFile.is_open());
 terminal=DEBUG_NativeExecutionResult(log.attachment);
 assert(terminal && terminal->failed);
 assert(DEBUG_ReleaseNativeExecutionResult(log.attachment,terminal->operation));
 debugging=true;debug_running=false;
 for(bool thrown:{false,true}) {
  reset();native_calls=handled=loop_effects=host_pumps=0;
  if(thrown)throw_at=1;else decoder_return=27;
  auto e=Debugger_Step(10);
  assert(e.type==DebuggerStopType::Error && DEBUG_ContinuationUnavailable());
  auto *L=luaL_newstate();luaL_openlibs(L);
  lua_pushcfunction(L,attempt);lua_setglobal(L,"internal_attempt");
  assert(luaL_dostring(L,"local ok,v=pcall(internal_attempt); assert(ok and v)")==LUA_OK);
  lua_close(L);
 }
 std::cout<<"F01 Lua-controlled extracted native step/result/manual-loop denial after decoder return AND simulated throw PASS\n";
}
'''
w=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'stopped-native';w.mkdir(exist_ok=True)
(w/'native.cpp').write_text(cpp)
flags=subprocess.check_output(['pkg-config','--cflags','--libs','lua5.4'],text=True).split()
subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-I'+str(root/'include'),'-I'+str(root/'src/debug'),str(w/'native.cpp'),'-o',str(w/'native')]+flags,check=True)
subprocess.run([str(w/'native')],check=True,cwd=w)
