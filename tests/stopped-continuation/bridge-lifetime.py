"""Production bridge queue/loss seams with deterministic socket/native doubles.
Not a real transport or emulator vertical.
"""
import os, pathlib, subprocess, runpy
root=pathlib.Path(__file__).resolve().parents[2]
f=runpy.run_path(str(root/'tests/lua-live-control/phase-loop.py'))['function']
s=(root/'src/debug/debug_mcp.cpp').read_text()
cpp=r'''
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#define C_HEAVY_DEBUG 1
#include "native_debug_execution.h"
struct Message {uint64_t connection;std::string text;};
static std::atomic<bool> g_running{true};
static std::atomic<uint64_t> g_connection{1},g_departed{0},g_retired{0};
static NativeDebug::Attachment g_native_attachment{1};
static NativeDebug::Attachment DEBUG_AttachNativeExecution(NativeDebug::Frontend,uint64_t principal){return {principal};}
static uint64_t g_poll_connection=1;
static std::mutex g_incoming_mutex,g_outgoing_mutex;
static std::deque<Message> g_incoming,g_outgoing;
static std::string g_pending_step;
static bool g_pending_resume=false;
static constexpr unsigned MAX_OUTGOING_MESSAGES=1024;
static int sends=0,commands=0,detaches=0,releases=0;
static bool send_ok=true,detach_ok=true;
static bool execution_pending=false,execution_active=false;
static bool SendAll(const std::string&){++sends;return send_ok;}
static bool DEBUG_DetachNativeExecution(NativeDebug::Attachment){++detaches;if(!detach_ok || execution_active)return false;execution_pending=false;return true;}
static NativeDebug::Result terminal;
static bool have_result=false,release_ok=true;
static const NativeDebug::Result *DEBUG_NativeExecutionResult(NativeDebug::Attachment){return have_result?&terminal:nullptr;}
static bool DEBUG_ReleaseNativeExecutionResult(NativeDebug::Attachment a,uint64_t){assert(a.serial==g_native_attachment.serial);++releases;return release_ok;}
static int terminal_events=0;
static std::string terminal_event_data;
static void ControlServer_SendEvent(const std::string &event,const std::string &data){assert(event=="execution_terminal");++terminal_events;terminal_event_data=data;}
static int responses=0,executions=0;
static bool response_ok=false,execute_ok=false;
static bool DEBUG_NativeExecutionInFlight(){return execution_pending || execution_active;}
static bool DEBUG_NativeExecutionPending(){return execution_pending;}
static void SendResponse(const std::string&,bool ok,const std::vector<std::string>&){++responses;response_ok=ok;}
static void SendErrorResponse(const std::string&,const std::string&){++responses;response_ok=false;}
static bool DEBUG_ContinuationUnavailable(){return false;}
namespace NativeControl {static bool rawEffectAllowed(){return true;}}
static NativeDebug::Context DEBUG_NativeExecutionContext(){return {1,1};}
static int step_requests=0;
static bool claim_ok=true;
static int claim_releases=0;
static NativeDebug::Admission step_admission=NativeDebug::Admission::Accepted;
static bool DEBUG_AdmitNativeEffect(NativeDebug::Attachment a){return claim_ok && a.serial==g_native_attachment.serial;}
static NativeDebug::Request last_request;
static NativeDebug::Admission DEBUG_RequestNativeExecution(NativeDebug::Request r){last_request=r;assert(r.frontend==NativeDebug::Frontend::Bridge && r.attachment.serial==g_native_attachment.serial);if(!claim_ok)return NativeDebug::Admission::UnsafeContext;++step_requests;return step_admission;}
static int expression_reads=0;
static bool DEBUG_ParseInterruptArgument(const char *text,uint8_t &value){
 ++expression_reads;
 std::string s(text);if(s==" 21"){value=0x21;return true;}
 if(s==" fF  "){value=0xff;return true;}return false;
}
static int log_reads=0;
static void DEBUG_ParseLogArgument(const char *,int &value){++log_reads;value=3;}
static bool DEBUG_ExecuteSessionCommand(const char*,NativeDebug::Attachment a){assert(a.serial==g_native_attachment.serial);++executions;execution_pending=execute_ok;return execute_ok;}
static bool DEBUG_ResumeNativeExecution(NativeDebug::Frontend frontend,bool,bool,NativeDebug::Attachment){assert(frontend==NativeDebug::Frontend::Bridge);++executions;execution_pending=execute_ok;return execute_ok;}
static void DEBUG_EnableDebugger(){}
static void BeginCapture(){}
static std::vector<std::string> EndCapture(){return {};}
'''
cpp+=s[s.index('struct ControlRequest {'):s.index('void BeginCapture()')]
cpp+='\n'+f(s,'bool ParseControlRequest(')+'\n'
cpp+='\n'+f(s,'void ProcessControlCommand(').replace('    ControlRequest request;', '    ++commands;\n    ControlRequest request;')+'\n'
for sig in ['bool PopIncoming(', 'bool FlushOutgoing(', 'void ControlServer_Send(std::string message)', 'void ControlServer_RetireDeparture()', 'void ControlServer_Poll()']:
    cpp+='\n'+f(s,sig)+'\n'
cpp+=r'''
int main(){
 claim_ok=false;
 ProcessControlCommand("REQ denied-log EXEC LOG 3");
 assert(!response_ok && log_reads==0);
 claim_ok=true;
 for(const auto *word:{"LOG","LOGS","LOGL","LOGC"}) {
  ProcessControlCommand(std::string("REQ log EXEC ")+word+" 3");
  assert(response_ok && last_request.log && last_request.resume && last_request.log_count==3);
  assert(last_request.frontend==NativeDebug::Frontend::Bridge);
 }
 assert(log_reads==4);
 g_pending_resume=false;step_requests=0;responses=0;commands=0;
 ControlServer_Send("first");assert(g_outgoing.size()==1);
 send_ok=false;assert(!FlushOutgoing() && sends==1 && g_outgoing.empty());
 // Failed send removed before return, so reconnect cannot replay it.
 g_connection=2;send_ok=true;assert(FlushOutgoing() && sends==1);
 g_outgoing.push_back({1,"old"});g_outgoing.push_back({2,"new"});
 assert(FlushOutgoing() && sends==2 && g_outgoing.empty());
 ControlServer_Send("late old reply");assert(g_outgoing.empty());
 g_connection=0;g_departed=2;g_pending_step="old-step";
 g_incoming.push_back({2,"old-command"});g_outgoing.push_back({2,"old-reply"});
 detach_ok=false;ControlServer_Poll();
 assert(g_retired==0 && g_pending_step=="old-step" && !commands);
 detach_ok=true;ControlServer_Poll();
 assert(g_retired==2 && g_pending_step.empty() && g_incoming.empty() && g_outgoing.empty());
 g_connection=3;g_incoming.push_back({2,"stale"});g_incoming.push_back({3,"fresh"});
 ControlServer_Poll();assert(commands==1 && g_poll_connection==3);
 g_pending_step="connected-result";have_result=true;release_ok=false;
 const int before_reply=responses;
 ControlServer_Poll();assert(releases==1 && g_pending_step=="connected-result" && responses==before_reply);
 ControlServer_Poll();assert(releases==2 && responses==before_reply);
 release_ok=true;
 ControlServer_Poll();assert(releases==3 && g_pending_step.empty() && responses==before_reply+1);
 g_pending_resume=true;release_ok=false;
 const int before_commands=commands;
 g_incoming.push_back({3,"REQ held PING"});
 ControlServer_Poll();assert(g_pending_resume && commands==before_commands && g_incoming.size()==1);
 terminal.operation=77;terminal.budget_exhausted=true;terminal.decoder_calls=3;
 const int before_terminal_events=terminal_events;
 release_ok=true;ControlServer_Poll();
 assert(!g_pending_resume && commands==before_commands+1 && g_incoming.empty());
 assert(terminal_events==before_terminal_events+1 && terminal_event_data.find("operation=77 failed=0 budget_exhausted=1 decoder_calls=3")!=std::string::npos);
 ControlServer_Poll();assert(terminal_events==before_terminal_events+1);
 // Execution failure remains distinct from admission success and from a
 // cooperative budget stop; publication occurs once, after exact retirement.
 terminal.failed=true;terminal.budget_exhausted=false;
 g_pending_resume=true;release_ok=false;
 ControlServer_Poll();assert(terminal_events==before_terminal_events+1);
 release_ok=true;ControlServer_Poll();
 assert(terminal_events==before_terminal_events+2 && terminal_event_data.find("failed=1 budget_exhausted=0")!=std::string::npos);
 terminal.failed=false;
 int step_replies=responses, prior_executions=executions;
 claim_ok=false;ProcessControlCommand("REQ no-claim EXEC STEPIN");
 assert(!response_ok && step_requests==0 && executions==prior_executions && g_pending_step.empty());
 claim_ok=true;step_admission=NativeDebug::Admission::Capacity;
 ProcessControlCommand("REQ no-slot EXEC STEPIN");
 assert(!response_ok && step_requests==1 && claim_releases==0 && executions==prior_executions && g_pending_step.empty());
 step_admission=NativeDebug::Admission::Accepted;step_requests=0;step_replies=responses;
 ProcessControlCommand("REQ whitespace EXEC stepin   ");
 assert(step_requests==1 && g_pending_step=="whitespace" && responses==step_replies && executions==prior_executions);
 ProcessControlCommand("REQ duplicate EXEC STEPIN");
 assert(step_requests==1 && responses==step_replies+1 && !response_ok);
 // Completion uses the bridge-owned result, not interactive auto-release.
 have_result=true;ControlServer_Poll();
 assert(g_pending_step.empty() && responses==step_replies+2 && response_ok);
 int prior=responses;
 execute_ok=false;ProcessControlCommand("REQ refused EXEC RUN");
 assert(responses==prior+1 && !response_ok && executions==1);
 execute_ok=true;ProcessControlCommand("REQ accepted EXEC RUN");
 assert(responses==prior+2 && response_ok && executions==2);
 execution_pending=false;
 g_incoming.push_back({3,"REQ resume EXEC RUN"});
 g_incoming.push_back({3,"REQ later EXEC MEMREAD"});
 ControlServer_Poll();
 assert(execution_pending && executions==3 && g_incoming.size()==1);
 // Pending never drains ingress. Active refuses effects but accepts stop/ping.
 ControlServer_Poll();assert(executions==3 && g_incoming.size()==1);
 execution_pending=false;execution_active=true;
 const int before_active_response=responses;
 ControlServer_Poll();assert(executions==3 && g_incoming.empty() && responses==before_active_response+1 && !response_ok);
 g_incoming.push_back({3,"REQ stop BREAK"});
 ControlServer_Poll();assert(response_ok && executions==3);
 execution_active=false;ControlServer_Poll();
 assert(executions==3 && g_incoming.empty());
 // Pending departure is consumed at the pre-activation boundary, without
 // dispatching queued commands. Active detach retains resources until unwind.
 g_connection=0;g_departed=3;execution_pending=true;
 const int before_departure_commands=commands;
 ControlServer_RetireDeparture();
 assert(!execution_pending && g_retired==3 && commands==before_departure_commands);
 g_connection=4;g_departed=4;execution_active=true;g_native_attachment={4};
 g_pending_step="active-owned";
 ControlServer_RetireDeparture();
 assert(g_retired==3 && g_pending_step=="active-owned");
 execution_active=false;ControlServer_RetireDeparture();
 assert(g_retired==4 && g_pending_step.empty());
 const int before_interrupt=step_requests, before_parser=executions;
 const int reads_before_invalid=expression_reads, releases_before_invalid=claim_releases;
 for (const char *bad:{"REQ bad EXEC INT", "REQ bad EXEC INT 100", "REQ bad EXEC INTT gg", "REQ bad EXEC INT 21 extra"}) {
  ProcessControlCommand(bad);assert(!response_ok && step_requests==before_interrupt && executions==before_parser);
 }
 assert(expression_reads==reads_before_invalid+4 && claim_releases==releases_before_invalid);
 const int reads_before_denial=expression_reads;
 claim_ok=false;ProcessControlCommand("REQ no-claim EXEC INT 21");
 assert(expression_reads==reads_before_denial);
 assert(!response_ok && step_requests==before_interrupt && executions==before_parser);
 claim_ok=true;step_admission=NativeDebug::Admission::Capacity;
 const int before_release=claim_releases;
 ProcessControlCommand("REQ full EXEC INTT 21");
 assert(!response_ok && claim_releases==before_release && executions==before_parser);
 step_admission=NativeDebug::Admission::Accepted;
 ProcessControlCommand("REQ int EXEC INT 21");
 assert(response_ok && g_pending_resume && last_request.resume && last_request.interrupt==0x21);
 assert(last_request.action==NativeDebug::Request::Action::RunInterrupt && executions==before_parser);
 g_pending_resume=false;
 ProcessControlCommand("REQ trace EXEC INTT fF  ");
 assert(response_ok && g_pending_resume && !last_request.resume && last_request.interrupt==0xff);
 assert(last_request.action==NativeDebug::Request::Action::TraceInterrupt && executions==before_parser);
 g_pending_resume=false;
 puts("PASS bridge loss retirement, stale queues, no failed-send replay and resume admission response (seam doubles)");
}
'''
w=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'bridge-lifetime';w.mkdir(exist_ok=True)
(w/'check.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-I'+str(root/'include'),str(w/'check.cpp'),'-o',str(w/'check')],check=True)
subprocess.run([str(w/'check')],check=True)
