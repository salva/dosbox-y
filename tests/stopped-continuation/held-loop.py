"""Whole production DEBUG_Loop with host/UI doubles; not an emulator vertical.
A held turn must not service pending guest IRQs or resume on CS:IP changes.
"""
import os, pathlib, runpy, subprocess
root=pathlib.Path(__file__).resolve().parents[2]
f=runpy.run_path(str(root/'tests/lua-live-control/phase-loop.py'))['function']
source=(root/'src/debug/debug.cpp').read_text()
cpp=r'''
#include <cassert>
#include <cstdint>
#include "native_debug_execution.h"
using Bitu=unsigned;using LoopHandler=Bitu(void);
#define C_DEBUG_LUA 0
#define C_DYNAMIC_X86 0
static bool poisoned=false,debugging=true,debug_running=false,check_rescroll=false;
static bool logBuffSuppressConsoleNeedUpdate=false;
static unsigned host=0,keys=0,irq=0,guest=0,draws=0;
static uint32_t reg_eip=0;
static NativeDebug::Execution native_execution;
static bool DEBUG_ContinuationUnavailable(){return poisoned;}
static bool DEBUG_NativeExecutionBudgetExpired(){return false;}
static bool host_admit=false;
static void enqueue();
static void GFX_Events(){++host;++reg_eip;if(host_admit)enqueue();} // Host-side edit is not a resume grant.
static void SDL_Delay(int){}
static unsigned SDL_GetTicks(){return 0;}
static unsigned DEBUG_LastRunningUpdate=0;
static void SetCodeWinStart(){}
static void DEBUG_DrawScreen(){++draws;}
static Bitu DEBUG_Loop();
static Bitu other_loop(){++guest;return 0;}
static LoopHandler *selected=DEBUG_Loop,*old_loop=other_loop;
static LoopHandler *DOSBOX_GetLoop(){return selected;}
static void PIC_runIRQs(){++irq;}
static bool admit=false;
static void enqueue(){
 const auto h=native_execution.context(1);
 auto a=native_execution.attach(NativeDebug::Frontend::Bridge);
 NativeDebug::Request r;r.frontend=NativeDebug::Frontend::Bridge;
 r.expected=h;r.attachment=a;
 assert(native_execution.enqueue(r,h,true)==NativeDebug::Admission::Accepted);
}
static void ControlServer_Poll(){if(admit)enqueue();}
static struct {uint16_t useCS=0;uint32_t useEIP=0;int cursorPos=0;} codeViewData;
static void DEBUG_RefreshPage(int){}
static Bitu DEBUG_CheckKeys(){++keys;return 0;}
'''+f(source,'Bitu DEBUG_Loop(void) {')+r'''
int main(){
 for(unsigned i=0;i<4;++i)assert(DEBUG_Loop()==0);
 assert(host==4 && reg_eip==4 && keys==4 && !irq && !guest && selected==DEBUG_Loop);
 // Poison permits host events only, never input effects or pending IRQs.
 poisoned=true;DEBUG_Loop();assert(host==5 && keys==4 && !irq && !guest);
 poisoned=false;
 host_admit=true;DEBUG_Loop();
 assert(native_execution.state()==NativeDebug::State::Pending && host==6 && keys==4 && !irq && !guest);
 const auto attachment=native_execution.attach(NativeDebug::Frontend::Bridge);
 assert(native_execution.detach(attachment));host_admit=false;
 // Transport admission exits before host/keyboard work; dispatch belongs to
 // the outer native seam after this frame has unwound.
 admit=true;DEBUG_Loop();assert(native_execution.state()==NativeDebug::State::Pending);
 assert(host==6 && keys==4 && !irq && !guest);
 puts("PASS held debugger turn: no IRQ, implicit resume or guest loop (host/UI doubles)");
}
'''
cpp='#include <cstdio>\n'+cpp
w=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'held-debug-loop';w.mkdir(exist_ok=True)
(w/'check.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-I'+str(root/'include'),str(w/'check.cpp'),'-o',str(w/'check')],check=True)
subprocess.run([str(w/'check')],check=True)
