/* GPL-2.0-or-later. Private lean inspect owner; included in live owner's scope.
 * No save/load capability is advertised until strict profile qualification.
 */
NativeState::Job lean_job;
using LeanJob = NativeState::Job;
uint64_t lean_next=0,lean_generation=0,lean_loaded_owner=0,lean_poison_owner=0;
std::string lean_instance,lean_cwd,lean_build;
void LeanText(lua_State *L,const char *key,const std::string &value) {
    lua_pushlstring(L,value.data(),value.size());lua_setfield(L,-2,key);
}
void LeanText(lua_State *L,const char *key,const char *value) {
    lua_pushstring(L,value);lua_setfield(L,-2,key);
}
void LeanCounter(lua_State *L,const char *key,uint64_t value) {
    char text[32];snprintf(text,sizeof(text),"%llu",(unsigned long long)value);
    LeanText(L,key,text);
}
void LeanE(lua_State *L) {
    lua_newtable(L);LeanText(L,"instance",lean_instance);
    LeanCounter(L,"frame",DOSBOX_MachineServiceOwner().token);
    LeanCounter(L,"generation",lean_generation);
}
void LeanStartup() {
    char cwd[4097];
    if(!getcwd(cwd,sizeof(cwd))) E_Exit("Lean startup cwd unavailable");
    lean_cwd=cwd;
    unsigned char random[16];int fd=open("/dev/urandom",O_RDONLY|O_CLOEXEC);
    if(fd<0) E_Exit("Lean instance unavailable");
    const ssize_t got=read(fd,random,sizeof(random));close(fd);
    if(got!=sizeof(random)) E_Exit("Lean instance unavailable");
    const char *hex="0123456789abcdef";
    for(auto b:random) {lean_instance+=hex[b>>4];lean_instance+=hex[b&15];}
    // Exact running image identity, not checkout revision or guessed build label.
    int image=open("/proc/self/exe",O_RDONLY|O_CLOEXEC);
    if(image<0)E_Exit("Lean build identity unavailable");
    CapturePNG::SHA256 hash;uint8_t block[65536];bool ok=true;
    for(;;){ssize_t n=read(image,block,sizeof(block));if(n<0 && errno==EINTR)continue;
        if(n<0){ok=false;break;}if(!n)break;hash.update(block,size_t(n));}
    close(image);if(!ok)E_Exit("Lean build identity read failed");
    char digest[65];hash.finish(digest);lean_build=digest;
    signal(SIGPIPE,SIG_IGN);
}
// Named fresh launch target; not an alias or readiness assertion. Existing
// lean1 archive/active-EMS obligations remain separate and unqualified.
static const char *const lean_profile="exec-real-ro.bootstrap1";
bool LeanOwned() {
    return Debugger_LiveOwnsStop(DOSBOX_MachineServiceOwner().token) &&
        !strcmp(Debugger_LiveStopReason(),"deliberate");
}
bool lean_fatal_observed=false;
unsigned LeanSampleReadiness(char (&reasons)[32][129],bool held=false);
bool LeanPrepareFileIdentity(const std::function<bool()> &,SaveState::FileManifestIdentity &);
bool LeanExecutableReceiptCurrent();
void LeanSettle(const char *code) {
    if(!lean_job.pending)return;
    const char *run=lean_job.poisoned?"poisoned":LeanOwned()?"owned_stopped":Debugger_LiveEffectiveStopped()?"foreign_stopped":"running";
    const bool usable=!lean_job.poisoned && LeanOwned() &&
        DOSBOX_MachineServiceOwner().token==lean_job.lease.token;
    lean_job.settle(code,LiveNow(),lean_generation,run,usable);
    LOG_MSG("Lean inspect terminal id=%llu code=%s fd=-1 lease=0",(unsigned long long)lean_job.id,code);
}
void LeanAdvance(uint64_t id,uint64_t generation) {
    if(!id || !lean_job.pending || lean_job.id!=id || lean_job.lease.generation!=generation)return;
    assert(!live_active && !predicate_active && !predicate_closing);
    if(live_failed || !live_transport || live_transport->closed()) {LeanSettle("channel_lost");return;}
    const auto owner=DOSBOX_MachineServiceOwner();
    if(owner.depth!=2 || owner.kind!=MachineService::Kind::ShellExecGuest ||
       owner.token!=lean_job.lease.token || !LeanOwned() ||
       !NativeControl::owner().matches(lean_job.lease)) {LeanSettle("owner_lost");return;}
    if(lean_job.cancel_requested){LeanSettle("canceled");return;}
    if(LiveNow()>=lean_job.deadline){LeanSettle("deadline");return;}
    try {
        if(lean_job.save) {
            char reasons[32][129]={};
            if(LeanSampleReadiness(reasons,true)){LeanSettle("not_ready");return;}
            // Qualification itself can consume the remaining host budget.
            if(LiveNow()>=lean_job.deadline){LeanSettle("deadline");return;}
            if(!lean_job.writer) {
                auto stop=[](){return LiveNow()>=lean_job.deadline || !LeanExecutableReceiptCurrent();};
                if(!LeanPrepareFileIdentity(stop,lean_job.identity)){LeanSettle("identity_failed");return;}
                if(stop()){LeanSettle("deadline");return;}
                const auto slash=lean_job.path.rfind('/');
                const std::string parent=lean_job.path.substr(0,slash);
                lean_job.name=lean_job.path.substr(slash+1);
                if(lean_job.name.empty() || lean_job.name=="." || lean_job.name==".."){
                    LeanSettle("invalid_path");return;
                }
                lean_job.staging=".dosbox-y-"+lean_instance+"-"+std::to_string(id)+".tmp";
                lean_job.cleanup_path=parent+"/"+lean_job.staging;
                if(lean_job.cleanup_path.size()>4096){LeanSettle("path_too_long");return;}
                lean_job.directory=open(parent.empty()?"/":parent.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
                if(lean_job.directory<0){LeanSettle("open_failed");return;}
                // Directory lookup can block past the admitted deadline. Do not
                // create a staging effect after it returns expired.
                if(stop()){LeanSettle("deadline");return;}
                lean_job.fd=openat(lean_job.directory,lean_job.staging.c_str(),O_CREAT|O_EXCL|O_RDWR|O_CLOEXEC,0600);
                if(lean_job.fd<0){LeanSettle("open_failed");return;}
                lean_job.temporary=true;
                // Constructor pins registry only. Capture starts on another native turn.
                lean_job.writer.reset(new SaveState::ArchiveSave(SaveState::instance(),
                    lean_job.directory,lean_job.fd,lean_job.staging,lean_job.name,
                    [](const SaveState::Checkpoint &parts,std::string &manifest){
                        auto stop=[](){return LiveNow()>=lean_job.deadline || !LeanExecutableReceiptCurrent();};
                        if(!DOS_CheckpointValidateManifestDrives(lean_job.identity.drives,stop))return false;
                        return !stop() && SaveState::instance().resolvedFileManifest(lean_job.identity,parts,manifest);
                    },67108864,67108864));
                return;
            }
            if(lean_job.writer->stage()==SaveState::ArchiveSave::Stage::publish && !lean_job.archive_valid) {
                // Readback comparison has completed; hash exactly those verified bytes.
                struct stat st;
                if(fstat(lean_job.fd,&st) || st.st_size<=0 || st.st_size>67108864){LeanSettle("hash_failed");return;}
                CapturePNG::SHA256 hash;uint8_t block[65536];off_t offset=0;
                while(offset<st.st_size) {
                    if(LiveNow()>=lean_job.deadline){LeanSettle("deadline");return;}
                    ssize_t n=pread(lean_job.fd,block,size_t(std::min<off_t>(sizeof(block),st.st_size-offset)),offset);
                    if(n<0 && errno==EINTR)continue;
                    if(n<=0){LeanSettle("hash_failed");return;}
                    hash.update(block,size_t(n));offset+=n;
                }
                hash.finish(lean_job.archive_sha256);lean_job.archive_bytes=st.st_size;
                lean_job.archive_valid=true;return;
            }
            if(lean_job.writer->stage()==SaveState::ArchiveSave::Stage::publish) {
                auto stop=[](){return LiveNow()>=lean_job.deadline || !LeanExecutableReceiptCurrent();};
                if(!DOS_CheckpointValidateManifestDrives(lean_job.identity.drives,stop)){
                    LeanSettle("identity_changed");return;
                }
                if(stop()){LeanSettle("deadline");return;}
            }
            const auto result=lean_job.writer->step();
            if(result!=SaveState::ArchiveSave::Result::pending)
                LeanSettle(LiveNow()>=lean_job.deadline?"deadline":result==SaveState::ArchiveSave::Result::saved?"saved":
                    result==SaveState::ArchiveSave::Result::canceled?"canceled":"save_failed");
            return;
        }
        // Constructor pins metadata only on a later qualified, post-Lua turn.
        if(!lean_job.cursor) {
            lean_job.cursor.reset(new SaveState::ArchiveRead(lean_job.fd,
                SaveState::instance().componentNames(),67108864,67108864,"manifest.dyls"));
            LOG_MSG("Lean inspect cursor id=%llu depth=2 token=%llu lua=0 full_reply=%u",
                (unsigned long long)id,(unsigned long long)owner.token,
                unsigned(!live_transport->ordinary_available()));
        } else {
            const auto result=lean_job.cursor->step();
            LOG_MSG("Lean inspect step id=%llu lua=0 full_reply=%u result=%u",
                (unsigned long long)id,unsigned(!live_transport->ordinary_available()),unsigned(result));
            if(result==SaveState::ArchiveRead::Result::failed) {
                LeanSettle("invalid_archive");return;
            }
            if(result==SaveState::ArchiveRead::Result::complete) {
                std::string digest;uint64_t size=0;
                if(!lean_job.cursor->identity(digest,size)){LeanSettle("hash_failed");return;}
                memcpy(lean_job.archive_sha256,digest.c_str(),65);
                lean_job.archive_bytes=size;lean_job.archive_valid=true;
                // ZIP integrity alone is not admission. Sample actual native
                // profile/payload owners before dependency IO, then prepare the
                // destination identity from the same held frame and mounts.
                char reasons[32][129]={};
                if(LeanSampleReadiness(reasons,true)){LeanSettle("not_ready");return;}
                auto stop=[](){return LiveNow()>=lean_job.deadline ||
                    lean_job.cancel_requested || !LeanExecutableReceiptCurrent();};
                SaveState::FileManifestIdentity destination;
                if(!LeanPrepareFileIdentity(stop,destination)){
                    LeanSettle("identity_failed");return;
                }
                if(stop() || !SaveState::instance().preflightFileManifest(
                        lean_job.cursor->manifest(),destination,lean_job.cursor->parts())) {
                    LeanSettle("unsupported_manifest");return;
                }
                // Validation may discover readiness loss; repeat native
                // admission and the complete mount set before certifying it.
                if(LeanSampleReadiness(reasons,true) || stop() ||
                   !DOS_CheckpointValidateManifestDrives(destination.drives,stop)) {
                    LeanSettle("identity_changed");return;
                }
                if(lean_job.load) {
                    // All authority is checked on this native post-Lua frame.
                    // Any post-effect loss is fatal, never preflight_failed.
                    auto current=[&](){const auto now=DOSBOX_MachineServiceOwner();
                        return !stop() && !live_failed && live_transport && !live_transport->closed() &&
                            now.token==lean_job.lease.token && now.depth==2 &&
                            now.kind==MachineService::Kind::ShellExecGuest && LeanOwned() &&
                            NativeControl::owner().matches(lean_job.lease);};
                    if(lean_generation==UINT64_MAX){LeanSettle("generation_exhausted");return;}
                    try {
                        if(!SaveState::instance().installFileManifest(lean_job.cursor->manifest(),
                                destination,lean_job.cursor->parts(),current)){
                            LeanSettle("install_refused");return;
                        }
                        lean_job.mutated=true;lean_loaded_owner=owner.token;
                        entry_hold.load_eligible=false;entry_hold.launch=false;
                        if(!Debugger_LiveCheckpointStop(owner.token))throw SaveState::FileInstallFatal{};
                        // Stop establishment is an effectful native boundary too.
                        // Do not mint a usable E after authority/deadline/channel
                        // loss during that final transition.
                        if(!current())throw SaveState::FileInstallFatal{};
                        ++lean_generation;lean_job.loaded=true;
                        LeanSettle("loaded");
                    } catch(...) {
                        // Mark before settlement: even settlement failure cannot
                        // turn a partially installed guest into a runnable one.
                        lean_job.mutated=true;lean_job.poisoned=true;lean_poison_owner=owner.token;
                        LeanSettle("fatal_install");
                    }
                } else LeanSettle("inspected");
            }
        }
    } catch(...) {LeanSettle("preflight_failed");}
}
// Public rejections are data, never strings that a dispatcher guesses are safe.
// Call only after native resource scopes have unwound.
int LeanError(lua_State *L,const char *code) {
    lua_newtable(L);LeanText(L,"code",code);LeanText(L,"effect","none");
    return lua_error(L);
}
void LeanFields(lua_State *L,int table,const char *const *allowed) {
    table=lua_absindex(L,table);lua_pushnil(L);
    while(lua_next(L,table)) {
        if(lua_type(L,-2)!=LUA_TSTRING)LeanError(L,"invalid_arguments");
        size_t length=0;const char *name=lua_tolstring(L,-2,&length);
        bool found=false;
        for(unsigned i=0;allowed[i];i++)
            if(strlen(allowed[i])==length && !memcmp(name,allowed[i],length))found=true;
        if(!found || lua_type(L,-1)==LUA_TFUNCTION)LeanError(L,"invalid_arguments");
        lua_pop(L,1);
    }
}
void LeanArguments(lua_State *L) {
    if(lua_gettop(L)!=1 || lua_type(L,1)!=LUA_TTABLE)LeanError(L,"invalid_arguments");
    if(lua_getmetatable(L,1)){lua_pop(L,1);LeanError(L,"invalid_arguments");}
}
void LeanCheckE(lua_State *L) {
    if(lean_poison_owner==DOSBOX_MachineServiceOwner().token && lean_poison_owner)LeanError(L,"poisoned");
    lua_getfield(L,1,"E");
    if(!lua_istable(L,-1))LeanError(L,"invalid_arguments");
    // Nested authority is data too: never execute __index while validating E.
    if(lua_getmetatable(L,-1)){lua_pop(L,1);LeanError(L,"invalid_arguments");}
    const char *fields[]={"instance","frame","generation",nullptr};LeanFields(L,-1,fields);
    char frame[21];snprintf(frame,sizeof(frame),"%llu",(unsigned long long)DOSBOX_MachineServiceOwner().token);
    char generation[21];snprintf(generation,sizeof(generation),"%llu",(unsigned long long)lean_generation);
    const char *values[]={lean_instance.c_str(),frame,generation};
    bool stale=false;
    for(unsigned i=0;i<3;i++) {
        lua_getfield(L,-1,fields[i]);
        if(lua_type(L,-1)!=LUA_TSTRING)LeanError(L,"invalid_arguments");
        size_t length=0;const char *s=lua_tolstring(L,-1,&length);
        bool valid=true;
        if(i==0) {
            valid=length==32;
            for(size_t j=0;valid && j<length;j++)
                valid=(s[j]>='0' && s[j]<='9') || (s[j]>='a' && s[j]<='f');
        } else {
            valid=length>=1 && length<=20 && (length==1 || s[0]!='0');
            for(size_t j=0;valid && j<length;j++)valid=s[j]>='0' && s[j]<='9';
            if(valid && length==20)valid=memcmp(s,"18446744073709551615",20)<=0;
        }
        if(!valid)LeanError(L,"invalid_arguments");
        stale=stale || strlen(values[i])!=length || memcmp(s,values[i],length);
        lua_pop(L,1);
    }
    // Validate the whole object before classifying a well-typed identity as stale.
    // No resource/effect has been acquired at this boundary.
    if(stale)LeanError(L,"stale_E");
    lua_pop(L,1);
}
int LeanEntryArm(lua_State *L) {
    LeanArguments(L);
    const char *fields[]={"E","program","timeout_ms","hold_ms",nullptr};
    LeanFields(L,1,fields);LeanCheckE(L);
    const auto owner=DOSBOX_MachineServiceOwner();
    if(owner.depth!=1 || owner.kind!=MachineService::Kind::RootGuest || !LeanOwned() ||
       entry_hold.generation || entry_hold.launch || lean_job.id || NativeControl::owner().busy())
        return LeanError(L,"not_ready");
    const auto tasks=GFX_LuaTaskStatus();
    if(tasks.pending || tasks.held || PredicateEnabled() || Debugger_PredicateHeld())return LeanError(L,"not_ready");
    lua_getfield(L,1,"timeout_ms");if(!lua_isinteger(L,-1))return LeanError(L,"invalid_arguments");
    const auto timeout=lua_tointeger(L,-1);lua_pop(L,1);
    lua_getfield(L,1,"hold_ms");if(!lua_isinteger(L,-1))return LeanError(L,"invalid_arguments");
    const auto hold=lua_tointeger(L,-1);lua_pop(L,1);
    if(timeout<1 || timeout>30000 || hold<1 || hold>120000)return LeanError(L,"invalid_arguments");
    lua_getfield(L,1,"program");size_t size=0;const char *path=lua_tolstring(L,-1,&size);
    if(lua_type(L,-1)!=LUA_TSTRING || size<4 || size>255 || path[0]<'A' || path[0]>'Z' ||
       path[1]!=':' || path[2]!='/' || memchr(path,0,size))return LeanError(L,"invalid_arguments");
    // Same bounded exact ASCII8.3 namespace as bootstrap dependency inventory.
    size_t segment=3;unsigned dots=0,dot=0;
    for(size_t i=3;i<=size;i++){
        if(i==size || path[i]=='/'){
            const size_t length=i-segment;
            if(!length || (!dots && length>8) || (dots && (!dot || dot>8 || length-dot-1<1 || length-dot-1>3)))
                return LeanError(L,"invalid_arguments");
            segment=i+1;dots=dot=0;
        } else if(path[i]=='.'){if(dots++)return LeanError(L,"invalid_arguments");dot=unsigned(i-segment);}
        else if(!((path[i]>='A'&&path[i]<='Z') || (path[i]>='0'&&path[i]<='9') || path[i]=='_'))
            return LeanError(L,"invalid_arguments");
    }
    EntryHold prepared;prepared.program.assign(path,size);
    std::replace(prepared.program.begin()+2,prepared.program.end(),'/','\\');
    prepared.launch=true;prepared.lean=true;
    prepared.armed=true;prepared.owner=owner.token;prepared.generation=1;
    prepared.deadline=LiveNow()+uint64_t(timeout);prepared.hold_ms=uint64_t(hold);
    lua_newtable(L);LeanText(L,"outcome","completed");LeanText(L,"effect","complete");
    LeanText(L,"code","armed");LeanText(L,"run","owned_stopped");LeanE(L);lua_setfield(L,-2,"E");
    entry_hold=std::move(prepared);return 1; // no post-effect Lua allocation
}
int LeanStatus(lua_State *L) {
    LeanArguments(L);
    const char *fields[]={nullptr};LeanFields(L,1,fields);
    lua_newtable(L);LeanText(L,"owner",LeanOwned()?"owned":"foreign");
    LeanText(L,"run",LeanOwned()?"owned_stopped":Debugger_LiveEffectiveStopped()?"foreign_stopped":"running");
    LeanE(L);lua_setfield(L,-2,"E");
    if(lean_job.id)lua_pushstring(L,lean_job.handle.c_str());else lua_pushnil(L);
    lua_setfield(L,-2,"state_handle");
    const auto tasks=GFX_LuaTaskStatus();
    lua_pushboolean(L,NativeControl::owner().busy() || tasks.pending || tasks.held ||
        tasks.cleanup_state==unsigned(NativeInput::CleanupState::Failed));
    lua_setfield(L,-2,"input_blocked");
    LeanText(L,"entry",entry_hold.lean?(entry_hold.expired?"expired":entry_hold.hit?"held":"armed"):"none");
    if(entry_hold.lean && entry_hold.hit && !entry_hold.expired){lua_pushinteger(L,entry_hold.deadline);lua_setfield(L,-2,"hold_deadline_ms");}
    return 1;
}
int LeanDiscover(lua_State *L) {
    LeanArguments(L);
    const char *fields[]={nullptr};LeanFields(L,1,fields);
    lua_newtable(L);LeanText(L,"major","automation-1");LeanText(L,"startup_cwd",lean_cwd);
    lua_newtable(L);lua_setfield(L,-2,"capabilities"); // not yet qualified control/profile
    lua_newtable(L);lua_pushinteger(L,4096);lua_setfield(L,-2,"read_bytes");lua_setfield(L,-2,"limits");
    LeanText(L,"profile",lean_profile);
    LeanText(L,"build_id",lean_build);
    lua_newtable(L);
    const struct {const char *name;unsigned value;} limits[]={
        {"line_bytes",65536},{"archive_bytes",67108864},{"raw_bytes",67108864},
        {"manifest_bytes",65536},{"input_events",16},{"read_bytes",4096},
        {"snapshot_reads",16},{"memory_target_bytes",32}};
    for(auto limit:limits){lua_pushinteger(L,limit.value);lua_setfield(L,-2,limit.name);}
    lua_setfield(L,-2,"limits");
    return 1;
}
int LeanControl(lua_State *L) {
    LeanArguments(L);
    const char *fields[]={"E",nullptr};LeanFields(L,1,fields);LeanCheckE(L);
    if(NativeControl::owner().busy())return LeanError(L,"busy");
    const bool resume=lua_toboolean(L,lua_upvalueindex(1));
    if(resume && entry_hold.lean && entry_hold.expired)return LeanError(L,"entry_expired");
    // Finish allocating the successful receipt before changing execution state.
    // The native transition neither changes E nor calls Lua; OOM cannot hide it.
    lua_newtable(L);LeanText(L,"outcome","completed");LeanText(L,"effect","complete");
    LeanText(L,"run",resume?"running":"owned_stopped");LeanText(L,"code",resume?"resumed":"stopped");
    LeanE(L);lua_setfield(L,-2,"E");
    if(resume ? !Debugger_LiveResume(DOSBOX_MachineServiceOwner().token) :
                 !Debugger_LiveStop(DOSBOX_MachineServiceOwner().token))return LeanError(L,"wrong_owner");
    if(resume && entry_hold.lean && entry_hold.hit){entry_hold.load_eligible=false;entry_hold.launch=false;}
    return 1;
}
// Natural LOADNGO receipt is useful only in the same native guest frame.
// Do not infer identity from RunningProgram, a requested path or a stop alone.
bool LeanExecutableReceiptCurrent() {
    const auto owner=DOSBOX_MachineServiceOwner();
    return owner.kind==MachineService::Kind::ShellExecGuest && owner.depth==2 &&
        LeanOwned() && natural_executable.owner==owner.token &&
        natural_executable.psp && natural_executable.psp==dos.psp() &&
        !natural_executable.executable.empty();
}
// Native post-readiness save preparation. No Lua, lease, descriptor or Capture
// stages here. Scan cancellation/deadline and receipt validity are checked across
// host IO; caller must still qualify profile and payload owners before entry.
bool LeanPrepareFileIdentity(const std::function<bool()> &stop,
                             SaveState::FileManifestIdentity &out) {
    if(!stop || stop() || !LeanExecutableReceiptCurrent() || lean_build.size()!=64)return false;
    const auto token=DOSBOX_MachineServiceOwner().token;
    const auto psp=natural_executable.psp;
    const std::string executable=natural_executable.executable;
    auto invalid=[&](){return stop() || !LeanExecutableReceiptCurrent() ||
        DOSBOX_MachineServiceOwner().token!=token ||
        natural_executable.psp!=psp || natural_executable.executable!=executable;};
    SaveState::FileManifestIdentity value;
    for(unsigned i=0;i<64;i+=2) {
        auto nibble=[](char c)->int {
            if(c>='0' && c<='9')return c-'0';
            if(c>='a' && c<='f')return c-'a'+10;
            return -1;
        };
        const int a=nibble(lean_build[i]),b=nibble(lean_build[i+1]);
        if(a<0 || b<0)return false;
        value.build_sha256.push_back(char((a<<4)|b));
    }
    value.pointer_width=sizeof(void*);
    const uint16_t endian=1;value.endian=*reinterpret_cast<const uint8_t*>(&endian)==1?0:1;
    value.program=executable;
    if(!SaveState::instance().describeFileMachine(value.machine,lean_profile)){
        LOG_MSG("Lean identity refused: machine description");return false;
    }
    if(!SaveState::bootstrapFileMachineCatalogue(value.machine)){
        LOG_MSG("Lean identity refused: machine catalogue");return false;
    }
    if(invalid())return false;
    if(!DOS_CheckpointManifestDrives(invalid,value.drives)){
        LOG_MSG("Lean identity refused: drive manifest");return false;
    }
    if(invalid())return false;
    if(!SaveState::resolveFileManifestProgram(executable,value.drives,value.program_sha256)){
        LOG_MSG("Lean identity refused: executable resolution");return false;
    }
    if(!SaveState::bootstrapFileDependencies(value)){
        LOG_MSG("Lean identity refused: file dependencies");return false;
    }
    if(invalid())return false;
    out=std::move(value);return true;
}
// Existing native mixer query reports actual rate and mute separately from
// host audio availability. nosound is not a substitute for the selected mute.
bool LeanMixerProfileReady() {
    const uint32_t actual=Mixer_MIXQ();
    return (actual & 0xfffffu)==44100 && (actual & (1u<<30));
}
// Sample resolved native service owners, not requested config or manifest labels.
// This does not qualify their payloads or the protected-VCPI dependency.
bool LeanMemoryServicesProfileReady() {
    return !XMS_Active() && !EMS_Active();
}
// Profile excludes these devices; sample installed owners, not config text.
// Disabled-device negative tests do not qualify remaining device payloads.
bool LeanExcludedSoundDevicesAbsent() {
    return GUS_CheckpointAbsent() && TANDYSOUND_CheckpointAbsent() &&
        CMS_CheckpointAbsent() && !DISNEY_HasInit();
}
unsigned LeanSampleReadiness(char (&reasons)[32][129],bool held) {
    unsigned count=0;bool overflow=false;
    try {
        auto add=[&](const char *reason) {
            if(count>=32 || strlen(reason)>128){overflow=true;return;}
            memcpy(reasons[count++],reason,strlen(reason)+1);
        };
        const auto owner=DOSBOX_MachineServiceOwner();
        if(owner.kind!=MachineService::Kind::ShellExecGuest || owner.depth!=2 || !LeanOwned())
            add("requires_owned_depth2_stop");
        if(NativeControl::owner().busy() && !(held && NativeControl::owner().matches(lean_job.lease)))add("state_lease_active");
        if(!LeanExecutableReceiptCurrent())add("executable_provenance_unavailable");
        // Profile CPU requirements are sampled from the actual decoder/mode,
        // not inferred from a depth-2 stop or a successful legacy stream.
        if(cpudecoder!=CPU_Core_Normal_Run || cpu.pmode || (reg_flags & FLAG_VM))
            add("cpu_requires_real_normal");
        // Match actual resolved CPU configuration, not a normal-core label or
        // current real-mode state alone. Pending auto selection is not fixed.
        if(CPU_CycleMax!=3000 || CPU_CycleAutoAdjust ||
           CPU_AutoDetermineMode!=CPU_AUTODETERMINE_NONE ||
           CPU_ArchitectureType!=CPU_ARCHTYPE_MIXED || !enable_fpu)
            add("cpu_profile_mismatch");
        // bootstrap1 retains exactly VGA/16MiB; a smaller RAM image
        // or hidden high-memory bank is not a compatible selected profile.
        if(machine!=MCH_VGA || MEM_TotalPages()!=4096 || MEM_TotalPagesAt4GB()!=0)
            add("machine_memory_profile_mismatch");
        if(!GFX_CheckpointProfileReady())add("graphics_profile_mismatch");
        if(!MIDI_CheckpointProfileReady())add("midi_profile_mismatch");
        if(!LeanMixerProfileReady())add("mixer_profile_mismatch");
        if(!LeanMemoryServicesProfileReady())add("memory_services_profile_mismatch");
        if(!SB_CheckpointProfileReady())add("sb_resources_profile_mismatch");
        if(!OPL_CheckpointProfileReady())add("opl_profile_mismatch");
        if(!PCSPEAKER_CheckpointProfileReady())add("speaker_profile_mismatch");
        if(!LeanExcludedSoundDevicesAbsent())add("excluded_sound_device_active");
        uint32_t points=0;
        if(PredicateEnabled() || Debugger_PredicateHeld() || Debugger_TraceActive() ||
           !strcmp(Debugger_ExecutionTarget().reason,"armed") ||
           Debugger_BreakpointList(nullptr,0,&points,true)!=DebuggerBreakpointFailure::None || points)
            add("instrumentation_active");
        const auto tasks=GFX_LuaTaskStatus();
        if(tasks.pending || tasks.held || tasks.cleanup_state==unsigned(NativeInput::CleanupState::Failed))
            add("input_active");
        if(!KEYBOARD_CheckpointNeutral())add("keyboard_not_neutral");
        if(!Mouse_CheckpointNeutral() || !GFX_CheckpointReady())add("physical_input_or_tasks_active");
        for(const auto &reason:SaveState::instance().fileStateRejections())add(reason.c_str());
        // These prerequisites are not represented by legacy stream success.
        const char *console_reason=DOS_CheckpointConsoleRejection();
        if(*console_reason)add(console_reason);
        // The exact resolved description/catalogue below validates owner,
        // resources and dependency topology. An unconditional placeholder here
        // previously denied even a completely validated selected graph.
        bool live_search=false,unknown_search_owner=false,search_history_unknown=false,terminal_excess=false;
        DOS_CheckpointSearchInventory(live_search,unknown_search_owner,search_history_unknown,terminal_excess);
        if(search_history_unknown)add("dos_search_history_unknown");
        if(terminal_excess)add("dos_search_terminal_limit");
        if(live_search)add("dos_live_search_contexts");
        if(unknown_search_owner)add("dos_search_owner_unqualified");
        DOS_CheckpointSearchState search_state{};
        if(!DOS_CheckpointExportSearches(search_state))add("dos_search_capture_inventory_rejected");
        // Export validates bounded owner/terminal descriptors. The DOS DN18
        // payload embeds their SR inventory and preflights import; other DOS
        // payload/profile qualification still denies at its actual owner.

        // Schema encoding exists; incomplete enabled-owner inventories, not an
        // absent schema, prevent it. Query the same assembly used by identity
        // preparation without scanning host mounts or capturing live payloads.
        SaveState::FileMachineDescription description;
        std::string rejected_component;
        if(!SaveState::instance().describeFileMachine(description,lean_profile,&rejected_component)) {
            add("machine_description_unavailable");
            if(!rejected_component.empty())
                add(("machine_description_owner:"+rejected_component).c_str());
        } else if(!SaveState::bootstrapFileMachineCatalogue(description)) {
            add("machine_model_catalogue_mismatch");
            add("profile_dependency_validation_failed");
        }
        for(const auto &owner:description.owners)
            // Dormant printer payload admission is owned by ParallelPorts;
            // a file backend still has unrepresented external output effects.
            if(owner.model=="dosbox-x.parallel.file") {
                add("external_peripheral_dependency_unrepresented");break;
            }
    } catch(...) {count=0;strcpy(reasons[count++],"readiness_query_failed");}
    if(overflow) {
        if(count==32)--count;
        strcpy(reasons[count++],"additional_readiness_rejections");
    }
    return count;
}
int LeanReady(lua_State *L) {
    LeanArguments(L);
    const char *fields[]={"E",nullptr};LeanFields(L,1,fields);LeanCheckE(L);
    // Allocate result storage before native sampling. This is an observational
    // query, not a lease or a claim that later admission may skip rechecking.
    lua_newtable(L);lua_newtable(L);lua_setfield(L,-2,"reasons");
    const int result=lua_absindex(L,-1);
    // Resource-owning C++ scope must return before any Lua allocation/error.
    // Bounded diagnostic projection; never truncate to a falsely ready result.
    char reasons[32][129]={};
    const unsigned count=LeanSampleReadiness(reasons);
    lua_pushboolean(L,count==0);lua_setfield(L,result,"ready");
    lua_getfield(L,result,"reasons");
    for(unsigned i=0;i<count;i++){lua_pushstring(L,reasons[i]);lua_rawseti(L,-2,i+1);}
    lua_pop(L,1);return 1;
}
int LeanState(lua_State *L) {
    LeanArguments(L);
    const char *fields[]={"E","action","path","timeout_ms",nullptr};LeanFields(L,1,fields);LeanCheckE(L);
    lua_getfield(L,1,"action");size_t action_length=0;
    const char *action=lua_tolstring(L,-1,&action_length);
    const bool inspect=lua_type(L,-1)==LUA_TSTRING && action_length==7 && !memcmp(action,"inspect",7);lua_pop(L,1);
    // Save shares the actual query sampler. It may not acquire a lease or
    // create a staging file while any strict owner/profile dependency denies.
    const bool save=action_length==4 && action && !memcmp(action,"save",4);
    const bool load=action_length==4 && action && !memcmp(action,"load",4);
    if(!inspect && !save && !load)return LeanError(L,"unsupported");
    if(DEBUG_NativeExecutionInFlight())return LeanError(L,"busy");
    lua_getfield(L,1,"timeout_ms");if(!lua_isinteger(L,-1))return LeanError(L,"invalid_arguments");const lua_Integer timeout=lua_tointeger(L,-1);lua_pop(L,1);
    if(timeout<1 || timeout>30000)return LeanError(L,"invalid_arguments");
    lua_getfield(L,1,"path");size_t length=0;const char *path=lua_tolstring(L,-1,&length);
    if(lua_type(L,-1)!=LUA_TSTRING || !length || length>4096 || memchr(path,0,length))return LeanError(L,"invalid_arguments");
    if(load && lean_loaded_owner==DOSBOX_MachineServiceOwner().token)return LeanError(L,"load_consumed");
    if(load && (!entry_hold.lean || !entry_hold.hit || !entry_hold.load_eligible ||
       entry_hold.expired || entry_hold.owner!=DOSBOX_MachineServiceOwner().token ||
       LiveNow()>=entry_hold.deadline))return LeanError(L,"entry_required");
    if(lean_job.id || NativeControl::owner().busy())return LeanError(L,"busy");
    const auto owner=DOSBOX_MachineServiceOwner();
    if(owner.kind!=MachineService::Kind::ShellExecGuest || owner.depth!=2 || !LeanOwned() ||
       PredicateEnabled() || Debugger_PredicateHeld() || !strcmp(Debugger_ExecutionTarget().reason,"armed"))
        return LeanError(L,"not_ready");
    uint32_t breakpoint_count=0;
    if(Debugger_TraceActive() || Debugger_BreakpointList(nullptr,0,&breakpoint_count,true)!=DebuggerBreakpointFailure::None || breakpoint_count)
        return LeanError(L,"instrumentation_active");
    const auto tasks=GFX_LuaTaskStatus();
    if(tasks.pending || tasks.held || tasks.cleanup_state==unsigned(NativeInput::CleanupState::Failed))
        return LeanError(L,"input_active");
    if(save || load) {
        char reasons[32][129]={};
        if(LeanSampleReadiness(reasons))return LeanError(L,"not_ready");
        // Native identity scan and staging creation belong to post-Lua service.

    }
    if(lean_next==UINT64_MAX)return LeanError(L,"limit");
    // Build the entire admission receipt BEFORE any native resources exist.
    // Lua OOM longjmps; it cannot unwind a lease or an open descriptor.
    char receipt_handle[96];
    snprintf(receipt_handle,sizeof(receipt_handle),"%s:state:%llu",lean_instance.c_str(),
             (unsigned long long)(lean_next+1));
    const uint64_t receipt_start=LiveNow();
    lua_newtable(L);LeanText(L,"handle",receipt_handle);LeanText(L,"kind","state");
    lua_pushinteger(L,receipt_start);lua_setfield(L,-2,"host_start_ms");
    lua_pushinteger(L,receipt_start+timeout);lua_setfield(L,-2,"native_deadline_ms");
    // Native resource scope returns an error before calling luaL_error (C Lua longjmp).
    const char *error=nullptr;
    NativeControl::Lease admitted_lease;
    try {
        const std::string resolved=path[0]=='/'?std::string(path,length):lean_cwd+"/"+std::string(path,length);
        if(resolved.size()>4096)error="path_too_long";
        else {
            auto &control=NativeControl::owner();
            if(control.acquire({owner.token,0},owner,DOSBOX_MachineServiceRelation(owner.token),0,true)!=NativeControl::Admission::ok)error="busy";
            else {
                const auto lease=control.lease();
                admitted_lease=lease;
                lean_job.path=resolved;
                lean_job.handle=receipt_handle;
                int fd=save?-1:open(resolved.c_str(),O_RDONLY|O_CLOEXEC|O_NONBLOCK);
                struct stat st={};
                if(!save && (fd<0 || fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size>67108864)) {
                    if(fd>=0)close(fd);
                    control.release(lease);error="open_failed";
                } else {
                    lean_job.id=++lean_next;lean_job.lease=lease;lean_job.fd=fd;lean_job.save=save;lean_job.load=load;
                    lean_job.start=receipt_start;lean_job.deadline=receipt_start+timeout;
                    if(!DOSBOX_EnqueueMachineService(owner.token)) {
                        if(lean_job.fd>=0)close(lean_job.fd);
                        lean_job.fd=-1;
                        control.release(lease);lean_job=LeanJob{};error="enqueue_failed";
                    } else lean_job.pending=true;
                    if(!error)LOG_MSG("Lean inspect admission id=%llu stages=0 depth=2 token=%llu",(unsigned long long)lean_job.id,(unsigned long long)owner.token);
                }
            }
        }
    }
    catch(...) {
        lean_job.cursor.reset();
        if(lean_job.fd>=0)close(lean_job.fd);
        NativeControl::owner().release(admitted_lease);
        lean_job=LeanJob{};
        error="admission_failed";
    }
    if(error)return LeanError(L,error);
    return 1; // prebuilt receipt is still on top; no post-admission Lua allocation
}
int LeanJobControl(lua_State *L) {
    LeanArguments(L);
    const char *fields[]={"handle",nullptr};LeanFields(L,1,fields);
    lua_getfield(L,1,"handle");size_t n=0;const char *h=lua_tolstring(L,-1,&n);
    if(lua_type(L,-1)!=LUA_TSTRING || !lean_job.id || n!=lean_job.handle.size() || memcmp(h,lean_job.handle.data(),n))return LeanError(L,"unknown_handle");
    const int op=lua_tointeger(L,lua_upvalueindex(1));
    if(op==2) {
        if(lean_job.pending)return LeanError(L,"pending");
        if(lean_job.cleanup_failed)return LeanError(L,"cleanup_failed");
        if(lean_job.poisoned)return LeanError(L,"poisoned");
        // Allocation failure must leave the terminal retrievable/releasable.
        lua_newtable(L);lua_pushboolean(L,true);lua_setfield(L,-2,"released");
        const bool retired=lean_job.retire();assert(retired);(void)retired;return 1;
    }
    lua_newtable(L);LeanText(L,"state",lean_job.pending?"pending":"terminal");
    if(lean_job.pending){
        LeanText(L,"stage","preflight");
        // All Lua allocation precedes the cancellation effect and service rearm.
        if(op==1){lean_job.cancel_requested=true;DOSBOX_RequestMachineService();}
        return 1;
    }
    if(lean_job.poisoned)lean_fatal_observed=true;
    lua_pushinteger(L,lean_job.end);lua_setfield(L,-2,"host_end_ms");
    lua_newtable(L);LeanText(L,"outcome",(!strcmp(lean_job.code,"saved") || !strcmp(lean_job.code,"inspected") || !strcmp(lean_job.code,"loaded"))?"completed":!strcmp(lean_job.code,"canceled")?"canceled":"failed");
    LeanText(L,"effect",lean_job.save?(lean_job.published?(!strcmp(lean_job.code,"saved")?"complete":"partial"):lean_job.temporary?"partial":"none"):lean_job.mutated?(lean_job.loaded?"complete":"partial"):"none");LeanText(L,"run",lean_job.run);LeanText(L,"code",lean_job.code);
    // Retain admission E, never synthesize authority from a later current frame.
    if(lean_job.usable_E) {lua_newtable(L);LeanText(L,"instance",lean_instance);LeanCounter(L,"frame",lean_job.lease.token);LeanCounter(L,"generation",lean_job.generation);} else lua_pushnil(L);lua_setfield(L,-2,"E");
    lua_setfield(L,-2,"receipt");lua_newtable(L);LeanText(L,"action",lean_job.save?"save":lean_job.load?"load":"inspect");LeanText(L,"path",lean_job.path);
    LeanText(L,"guest",lean_job.poisoned?"poisoned":lean_job.loaded?"loaded_stopped":"unchanged");LeanText(L,"file_effect",lean_job.published?"published":lean_job.temporary?"temporary":"none");LeanText(L,"entry","not_applicable");
    if(lean_job.save){lua_pushboolean(L,lean_job.durable);lua_setfield(L,-2,"durable");}
    if(lean_job.archive_valid){
        lua_newtable(L);LeanText(L,"sha256",lean_job.archive_sha256);
        lua_pushinteger(L,lean_job.archive_bytes);lua_setfield(L,-2,"bytes");
        LeanText(L,"build_id",lean_build);LeanText(L,"profile",lean_profile);lua_setfield(L,-2,"archive");
    }
    lua_newtable(L);LeanText(L,"state",lean_job.cleanup_attempted?(lean_job.cleanup_failed?"failed":"removed"):"none");
    if(lean_job.cleanup_failed){LeanText(L,"path",lean_job.cleanup_path);}
    lua_setfield(L,-2,"cleanup");lua_setfield(L,-2,"data");return 1;
}
// Queries share exact E and native lease admission with control/state owners.
// No raw diagnostic wrapper or page-handler read is exposed through this route.
void LeanReadAdmission(lua_State *L) {
    LeanCheckE(L);
    if(NativeControl::owner().busy())LeanError(L,"busy");
    if(!LeanOwned())LeanError(L,"wrong_owner");
}
int LeanRegisters(lua_State *L) {
    LeanArguments(L);const char *fields[]={"E","names",nullptr};LeanFields(L,1,fields);
    LeanReadAdmission(L);
    static const char *names[]={"EAX","EBX","ECX","EDX","ESI","EDI","EBP","ESP",
        "EIP","EFLAGS","CS","DS","ES","SS","FS","GS"};
    unsigned selected[16],count=0;uint32_t seen=0;
    lua_getfield(L,1,"names");
    if(lua_type(L,-1)!=LUA_TTABLE || lua_getmetatable(L,-1))return LeanError(L,"invalid_arguments");
    const int table=lua_absindex(L,-1);const size_t n=lua_rawlen(L,table);
    if(n<1 || n>16)return LeanError(L,"invalid_arguments");
    // Reject holes, keyed extras and noncanonical indices without metamethods.
    lua_pushnil(L);while(lua_next(L,table)) {
        if(!lua_isinteger(L,-2) || lua_tointeger(L,-2)<1 ||
           uint64_t(lua_tointeger(L,-2))>n)return LeanError(L,"invalid_arguments");
        ++count;lua_pop(L,1);
    }
    if(count!=n)return LeanError(L,"invalid_arguments");
    for(unsigned i=0;i<count;++i) {
        lua_rawgeti(L,table,i+1);size_t length=0;
        if(lua_type(L,-1)!=LUA_TSTRING)return LeanError(L,"invalid_arguments");
        const char *name=lua_tolstring(L,-1,&length);unsigned index=16;
        for(unsigned j=0;j<16;++j)if(strlen(names[j])==length && !memcmp(name,names[j],length))index=j;
        if(index==16 || (seen&(1u<<index)))return LeanError(L,"invalid_arguments");
        seen|=1u<<index;selected[i]=index;lua_pop(L,1);
    }
    const uint32_t values[]={reg_eax,reg_ebx,reg_ecx,reg_edx,reg_esi,reg_edi,reg_ebp,reg_esp,
        reg_eip,CPU_InspectFlags(),SegValue(cs),SegValue(ds),SegValue(es),SegValue(ss),SegValue(fs),SegValue(gs)};
    lua_newtable(L);LeanE(L);lua_setfield(L,-2,"E");LeanCounter(L,"guest_tick",PIC_Ticks);
    lua_newtable(L);for(unsigned i=0;i<count;++i){lua_newtable(L);
        LeanText(L,"name",names[selected[i]]);lua_pushinteger(L,values[selected[i]]);lua_setfield(L,-2,"value");
        lua_rawseti(L,-2,i+1);}
    lua_setfield(L,-2,"values");return 1;
}
int LeanReadMemory(lua_State *L) {
    LeanArguments(L);const char *fields[]={"E","address","length",nullptr};LeanFields(L,1,fields);
    LeanReadAdmission(L);
    lua_getfield(L,1,"address");if(!lua_isinteger(L,-1))return LeanError(L,"invalid_arguments");
    const lua_Integer address=lua_tointeger(L,-1);lua_pop(L,1);
    lua_getfield(L,1,"length");if(!lua_isinteger(L,-1))return LeanError(L,"invalid_arguments");
    const lua_Integer length=lua_tointeger(L,-1);lua_pop(L,1);
    if(address<0 || uint64_t(address)>UINT32_MAX || length<1 || length>4096 ||
       uint64_t(address)+uint64_t(length)>16u*1024u*1024u)return LeanError(L,"invalid_arguments");
    uint8_t bytes[4096];char hex[8192];
    if(!MEM_InspectPhysicalRam(uint32_t(address),uint32_t(length),bytes))return LeanError(L,"not_ram");
    const char *digits="0123456789abcdef";
    for(unsigned i=0;i<unsigned(length);++i){hex[2*i]=digits[bytes[i]>>4];hex[2*i+1]=digits[bytes[i]&15];}
    lua_newtable(L);LeanE(L);lua_setfield(L,-2,"E");LeanCounter(L,"guest_tick",PIC_Ticks);
    lua_pushinteger(L,address);lua_setfield(L,-2,"address");
    lua_pushlstring(L,hex,size_t(length)*2);lua_setfield(L,-2,"bytes");return 1;
}
int LeanUnsupported(lua_State *L) {
    LeanArguments(L);return LeanError(L,"unsupported");
}
void LeanRegister(lua_State *L) {
    lua_newtable(L);
    const struct {const char *name;lua_CFunction fn;} functions[]={
        {"registers",LeanRegisters},{"read_memory",LeanReadMemory},{"discover",LeanDiscover},{"status",LeanStatus},{"entry_arm",LeanEntryArm},{"state_ready",LeanReady},{"state_file",LeanState}};
    for(auto f:functions){lua_pushcfunction(L,f.fn);lua_setfield(L,-2,f.name);}
    for(int i=0;i<2;i++){lua_pushboolean(L,i);lua_pushcclosure(L,LeanControl,1);lua_setfield(L,-2,i?"resume":"stop");}
    const char *names[]={"poll","cancel","release"};
    for(int i=0;i<3;i++){lua_pushinteger(L,i);lua_pushcclosure(L,LeanJobControl,1);lua_setfield(L,-2,names[i]);}
    const char *unsupported[]={
        "input_sequence","input_edges","observe_frame","target_arm","run_snapshot",
        "pointer_geometry","pointer_observation","close",nullptr};
    for(unsigned i=0;unsupported[i];i++){
        lua_pushcfunction(L,LeanUnsupported);lua_setfield(L,-2,unsupported[i]);
    }
    lua_setglobal(L,"automation");
}
