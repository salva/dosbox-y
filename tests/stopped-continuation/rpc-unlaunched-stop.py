"""RPC unlaunched cancellation branch regression; no native-exit qualification."""
import os
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
s=(root/'src/agent/server/agent_server.cpp').read_text()
a=s.index('        } else if (!impl->target_may_exist &&',s.index('parsed.method == "session.stop"'))
b=s.index('        } else {',a)
branch=s[a:b]
# Compile the actual branch, not a rewritten condition; launched cases must
# reach the existing native termination path (represented by a counter here).
cpp=r'''
#include <string>
#include <map>
#include <cassert>
#include <cstdint>
struct JsonValue{};
struct Trace {void Stop(){}};
struct Impl {
 enum class SessionState {Starting, Failed, Stopped, Running, Exited};
 struct Operation {std::string id,stop_kind;SessionState terminal_state;bool complete=false;};
 struct Session {SessionState state;uint64_t next_operation=1,state_revision=0;
 std::map<std::string,Operation> operations;Trace trace;std::string last_stop_kind,last_stop_breakpoint_id;
 bool has_last_stop_breakpoint_address=false;};
 bool target_may_exist=false;
 struct Notify {void notify_all(){}} state_changed;
};
JsonValue SessionResult(const Impl::Session&){return {};}
JsonValue String(const std::string&){return {};}
void Add(JsonValue*,const char*,JsonValue){}
JsonValue AGENT_MakeJsonRpcResult(int,JsonValue){return {};}
int native_termination=0;
void stop(Impl *impl,Impl::Session *session){
 struct {int id=0;} parsed;JsonValue response;
 if(false){
''' + branch + r'''
 } else {++native_termination;}
}
int main(){
 for(auto state:{Impl::SessionState::Starting,Impl::SessionState::Failed}) {
  Impl impl;Impl::Session session;session.state=state;
  stop(&impl,&session);assert(session.state==Impl::SessionState::Exited);
  assert(session.last_stop_kind=="cancelled" && session.operations.size()==1);
  assert(session.operations.begin()->second.complete);
  impl.target_may_exist=true;session={};session.state=state;
  const int before=native_termination;stop(&impl,&session);
  assert(native_termination==before+1 && session.state==state && session.operations.empty());
 }
}
'''
w=Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'rpc-unlaunched-stop'
w.mkdir(exist_ok=True)
(w/'check.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++17','-Wall','-Wextra',str(w/'check.cpp'),'-o',str(w/'check')],check=True)
subprocess.run([str(w/'check')],check=True)
print('PASS actual RPC stop branch: only positively unlaunched work cancels; launched Starting/Failed requires native termination')
