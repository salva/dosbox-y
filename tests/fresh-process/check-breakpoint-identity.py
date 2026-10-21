"""Production breakpoint identity/deletion seam; not emulator qualification."""
from pathlib import Path
import os
import subprocess
root = Path(__file__).resolve().parents[2]
source = (root / 'src/debug/debug.cpp').read_text()
header = (root / 'src/debug/debug_common.h').read_text()
owner = header[header.index('enum class DebuggerBreakpointOwner'):header.index('enum class DebuggerStopType')]
delete = source[source.index('bool CBreakpoint::DeleteById('):source.index('void CBreakpoint::RetireMachineOwner(')]
retire = source[source.index('void CBreakpoint::RetireMachineOwner('):source.index('void DEBUG_MachineOwnerDeparting(')]
trace_depart = source[source.index('void DEBUG_AgentTraceOwnerDeparting(uint64_t token)\n{'):source.index('bool DEBUG_AgentTraceIsActive(void)\n{')]
indexed = source[source.index('bool CBreakpoint::DeleteByIndex('):source.index('CBreakpoint* CBreakpoint::FindPhysBreakpoint(')]
internal = source[source.index('bool CBreakpoint::DeleteInternalTemporaryById('):source.index('CBreakpoint* CBreakpoint::FindOtherActiveBreakpoint(')]
pointer_delete = source[source.index('bool CBreakpoint::DeleteBreakpoint(CBreakpoint*'):source.index('#if defined(C_DOSBOX_AGENT)\nuint64_t CBreakpoint::ConsumeLastTriggered')]
consume = source[source.index('uint64_t CBreakpoint::ConsumeLastTriggered('):source.index('#endif // C_DOSBOX_AGENT', source.index('uint64_t CBreakpoint::ConsumeLastTriggered('))]
enabled = source[source.index('bool CBreakpoint::CheckEnabledBreakpoint('):source.index('bool CBreakpoint::CheckIntBreakpoint(')]
interrupt = source[source.index('bool CBreakpoint::CheckIntBreakpoint('):source.index('void CBreakpoint::DeleteAll(')]
over = source[source.index('static uint64_t native_execution_breakpoint=0;'):source.index('#if defined(C_DOSBOX_AGENT)', source.index('static bool StepOver()'))]
cpp = r'''
#include <cstdint>
#include <list>
#include <cassert>
#include <cstring>
using Bitu=unsigned;
using PhysPt=uint64_t;
constexpr int BKPNT_PHYSICAL=1, BKPNT_INTERRUPT=2, BPINT_ALL=0x100;
PhysPt GetAddress(uint16_t seg,uint32_t off) {return (uint64_t(seg)<<4)+off;}
enum { cs };
uint16_t SegValue(int) {return 0x1234;}
uint32_t reg_eip=0x5678;
uint64_t recorded_id=0, recorded_hits=0;
''' + owner + r'''
void Debugger_RecordBreakpointStop(uint16_t seg,uint32_t off,uint64_t id,
 DebuggerBreakpointOwner,uint64_t hits,const char*) {
 assert(seg==0x1234 && off==0x5678);recorded_id=id;recorded_hits=hits;
}
struct CBreakpoint {
 uint64_t id;
 DebuggerBreakpointOwner owner;
 uint64_t machine_owner=0;
 uint64_t hits=0;
 int type=BKPNT_INTERRUPT;
 bool IsActive() const {return true;}
 bool IsEnabled() const {return true;}
 PhysPt GetLocation() const {return GetAddress(0x1234,0x5678);}
 int GetType() const {return type;}
 static bool CheckEnabledBreakpoint(uint16_t,uint32_t);
 uint8_t GetIntNr() const {return 0x21;}
 uint16_t GetValue() const {return BPINT_ALL;}
 uint16_t GetOther() const {return BPINT_ALL;}
 const char* GetLabel() const {return "interrupt";}
 void IncrementHitCount() {++hits;}
 uint64_t GetHitCount() const {return hits;}
 static bool CheckIntBreakpoint(PhysPt,uint8_t,uint16_t,uint16_t);
 uint64_t GetMachineOwner() const {return machine_owner;}
 static void RetireMachineOwner(uint64_t);
 uint64_t GetId() const {return id;}
 DebuggerBreakpointOwner GetOwner() const {return owner;}
 bool GetOnce() const {return true;}
 static bool DeleteBreakpoint(CBreakpoint*);
 static bool DeleteByIndex(uint16_t);
 static bool DeleteInternalTemporaryById(uint64_t, bool*);
 static CBreakpoint* FindPhysBreakpoint(uint16_t,uint32_t,bool);
 static CBreakpoint* AddBreakpoint(uint16_t,uint32_t,bool);
 void Activate(bool) {}
 static std::list<CBreakpoint*> BPoints;
 static uint64_t lastTriggered;
 static bool DeleteById(uint64_t, DebuggerBreakpointOwner, bool*);
 static uint64_t ConsumeLastTriggered();
};
std::list<CBreakpoint*> CBreakpoint::BPoints;
uint64_t CBreakpoint::lastTriggered=0;
static CBreakpoint *over_existing=nullptr;
CBreakpoint* CBreakpoint::FindPhysBreakpoint(uint16_t,uint32_t,bool) {return over_existing;}
CBreakpoint* CBreakpoint::AddBreakpoint(uint16_t,uint32_t,bool) {
 auto *bp=new CBreakpoint{30,DebuggerBreakpointOwner::Internal};
 BPoints.push_back(bp);return bp;
}
static const char *disassembly="call target";
static Bitu DasmI386(char *line,PhysPt,uint32_t,bool) {strcpy(line,disassembly);return 3;}
static struct {struct {bool big=false;} code;} cpu;
static bool exitLoop=true,debugging=true;
static bool logBuffSuppressConsole=false,logBuffSuppressConsoleNeedUpdate=false;
static void DEBUG_RefreshPage(int) {}
static void DrawCode() {}
struct Menu {
 Menu& get_item(const char*) {return *this;}
 Menu& check(bool) {return *this;}
 void refresh_item(Menu&) {}
} mainMenu;
''' + over + r'''
''' + delete + retire + consume + indexed + internal + pointer_delete + enabled + interrupt + r'''
static bool agent_trace_active=false;
static uint32_t agent_trace_remaining=0;
static uint64_t agent_trace_owner=0;
''' + trace_depart + r'''
int main() {
 using O=DebuggerBreakpointOwner;
 // Real Over decision and ID capture joined to production exact cleanup;
 // disassembler and UI are doubles, not a guest execution witness.
 assert(StepOver() && !debugging && !exitLoop);
 assert(native_execution_breakpoint==30 && CBreakpoint::BPoints.size()==1);
 assert(CBreakpoint::DeleteInternalTemporaryById(native_execution_breakpoint,nullptr));
 native_execution_breakpoint=0;
 auto *visible=new CBreakpoint{31,O::Ncurses};
 CBreakpoint::BPoints={visible};over_existing=visible;
 assert(StepOver() && !native_execution_breakpoint);
 assert(CBreakpoint::BPoints.front()==visible);
 assert(!CBreakpoint::DeleteInternalTemporaryById(31,nullptr));
 over_existing=nullptr;
 assert(CBreakpoint::DeleteBreakpoint(visible));
 disassembly="mov ax,bx";debugging=true;
 assert(!StepOver() && debugging && !native_execution_breakpoint);
 assert(CBreakpoint::BPoints.empty());
 for (const char *instruction : {"int 21", "loop target", "rep movsb"}) {
  disassembly=instruction;debugging=true;
  assert(StepOver() && !debugging && native_execution_breakpoint==30);
  assert(CBreakpoint::DeleteInternalTemporaryById(native_execution_breakpoint,nullptr));
  // Already-hit/removed temporary IDs are harmless cleanup, not another delete.
  assert(CBreakpoint::DeleteInternalTemporaryById(native_execution_breakpoint,nullptr));
  native_execution_breakpoint=0;
 }
 auto *interrupt_bp=new CBreakpoint{26,O::Ncurses};
 CBreakpoint::BPoints={interrupt_bp};
 assert(!CBreakpoint::CheckIntBreakpoint(0,0x20,0,0));
 assert(recorded_id==0 && CBreakpoint::BPoints.size()==1);
 assert(CBreakpoint::CheckIntBreakpoint(0,0x21,0,0));
 assert(recorded_id==26 && recorded_hits==1 && CBreakpoint::BPoints.empty());
 assert(CBreakpoint::ConsumeLastTriggered()==26);
 auto *physical_bp=new CBreakpoint{27,O::Agent};physical_bp->type=BKPNT_PHYSICAL;
 CBreakpoint::BPoints={physical_bp};
 assert(!CBreakpoint::CheckEnabledBreakpoint(0x1234,0x5679));
 assert(CBreakpoint::CheckEnabledBreakpoint(0x1234,0x5678));
 assert(recorded_id==27 && recorded_hits==1 && CBreakpoint::BPoints.empty());
 assert(CBreakpoint::ConsumeLastTriggered()==27);
 agent_trace_owner=100;agent_trace_active=true;agent_trace_remaining=7;
 DEBUG_AgentTraceOwnerDeparting(0);DEBUG_AgentTraceOwnerDeparting(101);
 assert(agent_trace_active && agent_trace_remaining==7);
 DEBUG_AgentTraceOwnerDeparting(100);DEBUG_AgentTraceOwnerDeparting(100);
 assert(!agent_trace_active && !agent_trace_remaining && !agent_trace_owner);
 auto *a=new CBreakpoint{17,O::Agent};
 auto *b=new CBreakpoint{18,O::Lua};
 CBreakpoint::BPoints={a,b};
 bool cleared=false;
 assert(!CBreakpoint::DeleteById(0,O::Agent,&cleared) && !cleared);
 assert(!CBreakpoint::DeleteById(18,O::Agent,&cleared) && !cleared);
 assert(!CBreakpoint::DeleteById(17,O::Lua,&cleared) && !cleared);
 // A hit receipt is a copied identity, still consumable after once-only
 // deletion, never a pointer to freed storage or an allocation address.
 CBreakpoint::lastTriggered=17;
 CBreakpoint::BPoints.remove(a);delete a; // once-only native hit removal
 assert(CBreakpoint::ConsumeLastTriggered()==17);
 assert(CBreakpoint::ConsumeLastTriggered()==0);
 auto *c=new CBreakpoint{19,O::Agent};
 CBreakpoint::BPoints.push_back(c);
 assert(CBreakpoint::DeleteById(17,O::Agent,&cleared) && !cleared);
 assert(CBreakpoint::BPoints.size()==2);
 CBreakpoint::lastTriggered=19;
 assert(CBreakpoint::DeleteById(19,O::Agent,&cleared) && cleared);
 assert(CBreakpoint::ConsumeLastTriggered()==0);
 assert(CBreakpoint::DeleteById(18,O::Lua,&cleared) && cleared);
 assert(CBreakpoint::BPoints.empty());
 auto *indexed_bp=new CBreakpoint{23,O::Ncurses};
 auto *internal_bp=new CBreakpoint{24,O::Internal};
 CBreakpoint::BPoints={indexed_bp,internal_bp};
 CBreakpoint::lastTriggered=23;
 assert(CBreakpoint::DeleteByIndex(0));
 assert(CBreakpoint::ConsumeLastTriggered()==0);
 CBreakpoint::lastTriggered=24;
 assert(CBreakpoint::DeleteInternalTemporaryById(24,&cleared) && cleared);
 assert(CBreakpoint::ConsumeLastTriggered()==0);
 auto *pointer_bp=new CBreakpoint{25,O::Ncurses};
 CBreakpoint::BPoints={pointer_bp};CBreakpoint::lastTriggered=25;
 assert(!CBreakpoint::DeleteBreakpoint(nullptr));
 assert(CBreakpoint::DeleteBreakpoint(pointer_bp));
 assert(CBreakpoint::ConsumeLastTriggered()==0);
 auto *d=new CBreakpoint{20,O::Agent,100};
 auto *e=new CBreakpoint{21,O::Agent,101};
 auto *f=new CBreakpoint{22,O::Lua,100};
 CBreakpoint::BPoints={d,e,f};
 CBreakpoint::RetireMachineOwner(0);assert(CBreakpoint::BPoints.size()==3);
 CBreakpoint::RetireMachineOwner(100);assert(CBreakpoint::BPoints.size()==2);
 CBreakpoint::RetireMachineOwner(100);assert(CBreakpoint::BPoints.size()==2);
 CBreakpoint::RetireMachineOwner(101);assert(CBreakpoint::BPoints.size()==1);
 assert(CBreakpoint::DeleteById(22,O::Lua,&cleared) && cleared);
}
'''
work = Path(os.environ['SAIVAGE_CARD_WORK_ROOT']) / 'breakpoint-identity-check'
work.mkdir(exist_ok=True)
(work / 'check.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++17','-Wall','-Wextra',str(work/'check.cpp'),'-o',str(work/'check')],check=True)
subprocess.run([str(work/'check')],check=True)
print('PASS native breakpoint copied IDs, owner deletion and stale-handle nonaliasing (seam fixture)')
