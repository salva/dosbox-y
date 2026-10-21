#!/usr/bin/env python3
"""Compile the production queue with native state doubles; no emulator runtime."""
import os,pathlib,subprocess
root=pathlib.Path(__file__).resolve().parents[2]
w=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'rpc-stop-queue'
w.mkdir(exist_ok=True)
(w/'config.h').write_text('#define C_DEBUG 1\n#define C_DOSBOX_AGENT 1\n')
(w/'debug.h').write_text('extern bool pending,active;\ninline bool DEBUG_NativeExecutionPending(){return pending;}\ninline bool DEBUG_NativeExecutionInFlight(){return pending||active;}\n')
(w/'check.cpp').write_text('''#include <cassert>
#include "agent/agent_bridge.h"
bool pending=false,active=false;
int main(){using namespace dosbox_agent;EmulationThreadQueue q;
assert(q.BindToCurrentThread());int effects=0,stops=0;
q.Submit([&](uint64_t){++effects;});
q.SubmitStop([&](uint64_t){++stops;});
pending=true;assert(q.Pump()==0 && !effects && !stops);
pending=false;active=true;
assert(q.Pump()==1 && !effects && stops==1);
assert(q.Pump()==0 && !effects);
active=false;assert(q.Pump()==1 && effects==1);
int order=0;
q.Submit([&](uint64_t){assert(order++==0);});
q.SubmitStop([&](uint64_t){++stops;});
q.Submit([&](uint64_t){assert(order++==1);});
active=true;assert(q.Pump()==1 && order==0 && stops==2);
assert(q.Pump()==0 && order==0);
active=false;assert(q.Pump()==2 && order==2);
q.Shutdown();assert(!q.SubmitStop([](uint64_t){}));
std::string error;assert(AGENT_RunQueueSelfTest(&error));
}
''')
subprocess.run(['c++','-std=c++17','-pthread','-I'+str(w),'-I'+str(root/'include'),str(root/'src/agent/bridge/agent_bridge.cpp'),str(w/'check.cpp'),'-o',str(w/'check')],check=True)
subprocess.run([str(w/'check')],check=True)
print('PASS production RPC queue pending exclusion, Active stop-only progress, deferred effects and queue self-test (native state doubles)')
