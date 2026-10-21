"""Native state settlement/retirement with explicit archive/FD dependencies.
Not whole-emulator or persistence qualification. Compile production Job and methods.
"""
from pathlib import Path
import os, subprocess
root = Path(__file__).resolve().parents[2]
w = Path(os.environ['SAIVAGE_CARD_WORK_ROOT']) / 'native-state-job-check'
w.mkdir(exist_ok=True)
header = (root/'include/native_state_job.h').read_text()
header = header.replace('#include "dosbox.h"', '').replace('#include "native_control_owner.h"', '')
source = (root/'src/debug/debug_common.cpp').read_text()
methods = source[source.index('void NativeState::Job::settle('):source.index('#endif // C_DEBUG_LUA')]
lua_source = (root/'src/debug/debug_lua.cpp').read_text()
departure = lua_source[lua_source.index('void Debugger_StateOwnerDeparting('):lua_source.index('void Debugger_LuaLivePump()')]
cpp = r'''
#include "native_control_owner.h"
#include <cassert>
#include <memory>
#include <string>
#include <vector>
#include <iostream>
static std::vector<int> events;
static bool fail_remove=false;
static int fail_close=-1;
int close(int fd) {events.push_back(fd);return fd==fail_close?-1:0;}
int unlinkat(int,const char *,int) {events.push_back(30);return fail_remove?-1:0;}
namespace SaveState {
struct FileManifestIdentity {};
enum class ArchivePublication {denied,published,published_cleanup_failed,published_cleanup_failed_durability_unknown};
struct ArchiveSave {
 ArchivePublication value=ArchivePublication::denied;
 ArchivePublication publication() {return value;}
 ~ArchiveSave(){events.push_back(10);}
};
struct ArchiveRead {~ArchiveRead(){events.push_back(20);}};
}
NativeControl::Owner &NativeControl::owner(){static Owner owner;return owner;}
''' + header + methods + r'''
NativeState::Job lean_job;
uint64_t lean_generation=2;
uint64_t LiveNow(){return 100;}
''' + departure + r'''
void admit(NativeState::Job &job) {
 auto &owner=NativeControl::owner();
 assert(owner.acquire({9,0},{MachineService::Kind::ShellExecGuest,9,2},
        MachineService::Relation::Current,0,true)==NativeControl::Admission::ok);
 job.id=1;job.pending=true;job.lease=owner.lease();job.fd=40;job.directory=50;
 job.temporary=true;job.staging="owned.tmp";
 job.writer.reset(new SaveState::ArchiveSave);
 job.cursor.reset(new SaveState::ArchiveRead);
}
int main(){
 // Exact owner departure settles even without a transport/session projection;
 // a foreign departure cannot consume another owner's lease or resources.
 admit(lean_job);
 Debugger_StateOwnerDeparting(0);Debugger_StateOwnerDeparting(8);
 assert(lean_job.pending && events.empty() && NativeControl::owner().busy());
 Debugger_StateOwnerDeparting(9);
 assert(!lean_job.pending && lean_job.id==1 && !lean_job.usable_E);
 assert(std::string(lean_job.code)=="owner_lost");
 assert((events==std::vector<int>{10,20,30,50,40}));
 Debugger_StateOwnerDeparting(9);assert(events.size()==5);
 assert(lean_job.retire());events.clear();
 // Real Coordinator Scope callback runs while the exact classified owner is
 // still current, including stack unwinding; foreign nested departure is inert.
 MachineService::Coordinator coordinator;
 {
  MachineService::Coordinator::Scope root_scope(coordinator,MachineService::Kind::RootGuest);
  try {
   MachineService::Coordinator::Scope guest_scope(coordinator,MachineService::Kind::ShellExecGuest,
      Debugger_StateOwnerDeparting);
   auto current=coordinator.current();
   assert(NativeControl::owner().acquire({current.token,0},current,
       coordinator.relation(current.token),0,true)==NativeControl::Admission::ok);
   lean_job.id=2;lean_job.pending=true;lean_job.lease=NativeControl::owner().lease();
   lean_job.fd=40;lean_job.cursor.reset(new SaveState::ArchiveRead);
   {
    MachineService::Coordinator::Scope nested(coordinator,MachineService::Kind::ShellExecGuest,
       Debugger_StateOwnerDeparting);
   }
   assert(lean_job.pending && events.empty());
   throw 42;
  } catch(int error){assert(error==42);}
  assert(!lean_job.pending && lean_job.id==2 && !NativeControl::owner().busy());
  assert((events==std::vector<int>{20,40}));
  assert(coordinator.depth()==1 && lean_job.retire());
 }
 events.clear();
 NativeState::Job job;
 admit(job);
 assert(!job.retire());
 job.settle("owner_lost",100,2,"failed",false);
 assert((events==std::vector<int>{10,20,30,50,40}));
 assert(!job.pending && !NativeControl::owner().busy() && job.id==1);
 assert(job.end==100 && job.generation==2 && !job.usable_E);
 // Terminal result immutable; repeated teardown does not repeat cleanup.
 job.settle("other",200,3,"running",true);
 assert(job.end==100 && std::string(job.code)=="owner_lost" && events.size()==5);
 assert(job.retire() && !job.id); // terminal-before-detach
 events.clear();admit(job);
 job.writer->value=SaveState::ArchivePublication::published;
 job.settle("channel_lost",300,4,"failed",false);
 assert(job.published && job.durable && job.cleanup_attempted);
 assert((events==std::vector<int>{10,20,50,40})); // no unlink of published file
 assert(job.retire() && !job.id); // teardown-settled
 events.clear();admit(job);job.poisoned=true;
 job.settle("load_failed",350,4,"poisoned",false);
 assert(!job.retire() && job.poisoned && job.id==1);
 // Exact process disposal is outside this in-memory harness.
 job.poisoned=false;assert(job.retire());
 events.clear();admit(job);fail_remove=true;
 job.settle("channel_lost",400,5,"failed",false);
 assert(job.cleanup_failed && !job.retire() && job.id==1);
 assert(!NativeControl::owner().busy() && job.fd==-1 && job.directory==-1);
 // Close failure has unknown descriptor effects: attempt each owned close once,
 // retain failed-cleanup evidence and refuse reuse, never retry a descriptor.
 fail_remove=false;job.cleanup_failed=false;assert(job.retire());
 for (int descriptor : {40,50}) {
  events.clear();admit(job);fail_close=descriptor;
  job.settle("channel_lost",500,6,"failed",false);
  assert((events==std::vector<int>{10,20,30,50,40}));
  assert(job.cleanup_failed && !job.retire() && job.id==1);
  job.settle("again",600,7,"running",true);
  assert(events.size()==5 && job.end==500);
  // Model explicit harness disposal, not successful production recovery.
  job.cleanup_failed=false;assert(job.retire());
 }
 events.clear();admit(job);job.temporary=false;fail_close=40;
 job.settle("inspected",700,8,"owned_stopped",true);
 assert(job.cleanup_attempted && job.cleanup_failed && !job.retire());
 assert((events==std::vector<int>{10,20,50,40}));
 std::cout<<"Native Job once-only settlement, close ordering, publication, terminal slot retirement and cleanup-failure retention PASS (doubles)\n";
}
'''
(w/'check.cpp').write_text(cpp)
subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-I'+str(root/'include'),str(w/'check.cpp'),'-o',str(w/'check')],check=True)
subprocess.run([str(w/'check')],check=True)
