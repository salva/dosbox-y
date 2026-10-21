"""Exercise the production debugger interrupt-expression parser (not emulator execution)."""
import os, pathlib, re, runpy, subprocess
root=pathlib.Path(__file__).resolve().parents[2]
function=runpy.run_path(str(root/'tests/lua-live-control/phase-loop.py'))['function']
s=(root/'src/debug/debug.cpp').read_text()
parser=function(s,'uint32_t GetHexValue(char* const str, char* &hex,bool *parsed,int exprge)')
adapter=function(s,'bool DEBUG_ParseInterruptArgument(const char *argument, uint8_t &interrupt)')
registers=sorted(set(re.findall(r'\breg_\w+',parser)))
flags=sorted(set(re.findall(r'\b(?:FLAG_\w+|(?<=GETFLAG\()\w+)',parser)))
cpp='''#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>
#include <cassert>
static void upcase(char *p){while(*p){*p=std::toupper(static_cast<unsigned char>(*p));++p;}}
enum {EXPR_BASE,EXPR_OR,EXPR_XOR,EXPR_AND,EXPR_BITSHIFT,EXPR_ADDSUB,EXPR_MULDIV};
struct {uint32_t cr0=0,cr4=0;} cpu;
struct {uint32_t cr2=0,cr3=0;} paging;
struct {uint32_t dta(){return 0;} uint32_t psp(){return 0;}} dos;
static bool dos_kernel_disabled=false;
static uint32_t cpu_sep_eip=0;
#define SegValue(x) 0
#define GETFLAG(x) 0
struct CDebugVar {static CDebugVar *FindVar(const std::string&){return nullptr;} uint32_t GetAdr(){return 0;}};
'''
cpp+='static uint32_t '+','.join(r+'=0' for r in registers)+';\n'
cpp+='static constexpr uint32_t FLAG_IOPL=0x3000;\n'
cpp+='uint32_t GetHexValue(char* const str,char* &hex,bool *parsed=nullptr,int exprge=EXPR_BASE);\n'
cpp+=parser+'\n'+adapter+'\n'+function(s,'void DEBUG_ParseLogArgument(')+'''
int main(){
 uint8_t value=0;reg_al=0x21;
 int count=0;
 for(const auto text:{"21"," al ","(20+1)","  aL  "}) {
  DEBUG_ParseLogArgument(text,count);assert(count==0x21);
 }
 DEBUG_ParseLogArgument("",count);assert(count==0);
 for(const auto text:{"21"," al ","(20+1)","121","\\\"ff\\\"","  fF  "}) {
  assert(DEBUG_ParseInterruptArgument(text,value));
  assert(value==(std::string(text).find("ff")!=std::string::npos || std::string(text).find("fF")!=std::string::npos ? 0xff:0x21));
 }
 for(const auto text:{"","   ","21 extra","xyz","21+xyz"}) assert(!DEBUG_ParseInterruptArgument(text,value));
}
'''
work=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'interrupt-expression'
work.mkdir(exist_ok=True)
(work/'check.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++14',str(work/'check.cpp'),'-o',str(work/'check')],check=True)
subprocess.run([str(work/'check')],check=True)
print('PASS production interrupt expression parser: registers, arithmetic, byte conversion, malformed input')
