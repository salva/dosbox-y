"""Real emulation queue implementation, with only native pending-state doubled.
Not an emulator/RPC qualification.
"""
import os, pathlib, subprocess
root=pathlib.Path(__file__).resolve().parents[2]
source=(root/'src/agent/bridge/agent_bridge.cpp').read_text()
source=source[source.index('namespace dosbox_agent {'):source.rindex('#endif')]
cpp=r'''
#include "agent/agent_bridge.h"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>
static bool pending=false, active=false;
static bool DEBUG_NativeExecutionPending(){return pending;}
static bool DEBUG_NativeExecutionInFlight(){return pending || active;}
'''+source+r'''
int main(){
 using namespace dosbox_agent;
 std::string error;assert(AGENT_RunQueueSelfTest(&error));
 EmulationThreadQueue queue;assert(queue.BindToCurrentThread());
 int effects=0;
 assert(queue.Submit([&](uint64_t){++effects;pending=true;}));
 assert(queue.Submit([&](uint64_t){effects+=10;}));
 assert(queue.Pump()==1 && effects==1);
 assert(queue.Pump()==0 && effects==1); // retained admission blocks repump
 pending=false;
 active=true;
 assert(queue.Pump()==0 && effects==1); // callback host pump cannot reenter
 active=false;
 assert(queue.Pump()==1 && effects==11);
 assert(queue.Pump()==0);
}
'''
work=pathlib.Path(os.environ['SAIVAGE_CARD_WORK_ROOT'])/'agent-queue-admission'
work.mkdir(exist_ok=True)
(work/'queue.cpp').write_text(cpp)
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-pthread','-I'+str(root/'include'),str(work/'queue.cpp'),'-o',str(work/'queue')],check=True)
subprocess.run([str(work/'queue')],check=True)
print('PASS real Agent queue preserves order and returns after native admission; queue self-test PASS')
