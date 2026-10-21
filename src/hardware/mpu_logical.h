#include <functional>
// Included after MPU-owned state; no MIDI, IRQ or event effects during preflight.
static bool MPU401_PrepareLogicalBytes(std::string &bytes, bool install, bool encode, std::function<bool()> *prepared)
{
    auto next=mpu;
    size_t at=0; bool ok=true;
    auto integer=[&](uint64_t &v,unsigned width) {
        if(encode) for(unsigned j=0;j<width;++j) bytes.push_back(char(v>>(8*j)));
        else {
            if(at+width>bytes.size()){ok=false;return;}
            v=0;for(unsigned j=0;j<width;++j)
                v|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);
            at+=width;
        }
    };
    auto field=[&](auto &value,unsigned width,uint64_t max) {
        uint64_t v=encode?uint64_t(value):0;integer(v,width);
        if(v>max)ok=false;
        if(!encode)value=static_cast<typename std::remove_reference<decltype(value)>::type>(v);
    };
    auto signed_value=[&](Bits &value) {
        uint64_t v=encode?uint64_t(int64_t(value)):0;integer(v,8);
        if(!encode){int64_t n=v<=INT64_MAX?int64_t(v):-1-int64_t(UINT64_MAX-v);
            if(n<std::numeric_limits<Bits>::min()||n>std::numeric_limits<Bits>::max())ok=false;
            else value=Bits(n);}
    };
    if(encode)bytes="MU01";
    else {if(bytes.size()<4||bytes.compare(0,4,"MU01"))return false;at=4;}
    field(next.intelligent,1,1);field(next.irq,1,15);
    if(next.intelligent!=mpu.intelligent||next.irq!=mpu.irq)return false;
    field(next.mode,1,M_INTELLIGENT);
    field(next.parser_length,4,UINT32_MAX);
    field(next.parser_count,8,std::numeric_limits<Bitu>::max());
    field(next.parser_position,1,7);
    for(auto &v:next.queue)field(v,1,255);
    // ReadData increments position after the final slot; MPU401_QUEUE itself
    // is a legitimate boundary cursor, normalized on the next access.
    field(next.queue_pos,1,MPU401_QUEUE);field(next.queue_used,1,MPU401_QUEUE);
    auto track=[&](decltype(next.condbuf) &t){
        signed_value(t.counter);for(auto &v:t.value)field(v,1,255);
        field(t.sys_val,1,255);field(t.vlength,1,8);field(t.length,1,8);
        field(t.type,1,T_COMMAND);
    };
    for(auto &t:next.playbuf)track(t);track(next.condbuf);
    auto &s=next.state;
    bool *flags[]={&s.conductor,&s.cond_req,&s.cond_set,&s.block_ack,
        &s.playing,&s.reset,&s.wsd,&s.wsm,&s.wsd_start,&s.irq_pending,
        &s.send_now,&s.eoi_scheduled};
    for(auto v:flags)field(*v,1,1);
    signed_value(s.data_onoff);
    if(s.data_onoff < -1 || s.data_onoff>2)ok=false;
    field(s.command_byte,1,255);field(s.cmd_pending,2,256);
    field(s.tmask,1,255);field(s.cmask,1,255);field(s.amask,1,255);
    field(s.midi_mask,2,65535);field(s.req_mask,2,65535);
    field(s.channel,1,7);field(s.old_chan,1,7);
    auto &c=next.clock;
    uint8_t *clocks[]={&c.timebase,&c.tempo,&c.tempo_rel,&c.tempo_grad,
        &c.cth_rate,&c.cth_counter,&c.cth_savecount};
    for(auto v:clocks)field(*v,1,255);field(c.clock_to_host,1,1);
    // These phases consume a *next-write cursor*, not a completed length.
    // Conductor writes value[vlength]; track path increments then writes
    // value[vlength-1]. UART/direct/command-data paths do not use those slots.
    if(ok && next.mode==M_INTELLIGENT && !s.command_byte && !s.wsd && !s.wsm) {
        if(s.cond_req && (s.data_onoff==1 || s.data_onoff==2) &&
           next.condbuf.vlength>=sizeof(next.condbuf.value))return false;
        if(!s.cond_req && s.data_onoff==1 &&
           next.playbuf[s.channel].vlength>=sizeof(next.playbuf[s.channel].value))return false;
    }
    if(!ok||(!encode&&at!=bytes.size()))return false;
    // Pointer-free state only. PIC queue and host MIDI backend are separate
    // coordinated owners; neither is reset, scheduled or called here.
    if(!encode && (install || prepared)){
        auto commit=[next](){mpu=next;return true;};
        if(prepared)*prepared=std::move(commit);else return commit();
    }
    return true;
}

static bool MPU401_LogicalBytes(std::string &bytes,bool install,bool encode) {
    return MPU401_PrepareLogicalBytes(bytes,install,encode,nullptr);
}
