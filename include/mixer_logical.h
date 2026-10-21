#ifndef DOSBOX_MIXER_LOGICAL_H
#define DOSBOX_MIXER_LOGICAL_H
// Guest-time channel record. Host audio queue/global mixer are separate owners.
#include "mixer.h"
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>

inline bool MIXER_ChannelLogicalBytes(MixerChannel &channel,std::string &bytes,bool install,bool encode) {
    MixerChannel next=channel;size_t at=0;bool ok=true;
    auto integer=[&](uint64_t &v,unsigned width){
        if(encode)for(unsigned j=0;j<width;++j)bytes.push_back(char(v>>(8*j)));
        else {if(at+width>bytes.size()){ok=false;return;}v=0;
            for(unsigned j=0;j<width;++j)v|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);at+=width;}
    };
    auto field=[&](auto &value,unsigned width,uint64_t max){
        uint64_t v=encode?uint64_t(value):0;integer(v,width);if(v>max)ok=false;
        if(!encode)value=static_cast<typename std::remove_reference<decltype(value)>::type>(v);
    };
    auto signed32=[&](int32_t &value){
        uint64_t v=encode?uint32_t(value):0;integer(v,4);
        if(!encode)value=v<=INT32_MAX?int32_t(v):int32_t(-1-int64_t(UINT32_MAX-v));
    };
    auto real=[&](float &value){
        static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,"channel binary32");
        uint32_t bits=0;if(encode)memcpy(&bits,&value,4);uint64_t v=bits;integer(v,4);
        if(!encode){bits=uint32_t(v);memcpy(&value,&bits,4);}if(!std::isfinite(value))ok=false;
    };
    if(encode)bytes="MC01";
    else {if(bytes.size()<4||bytes.compare(0,4,"MC01"))return false;at=4;}
    for(auto &v:next.volmain)real(v);
    for(auto &v:next.scale)real(v);
    for(auto &v:next.volmul)signed32(v);
    for(auto &row:next.lowpass)for(auto &v:row)signed32(v);
    signed32(next.lowpass_alpha);
    field(next.lowpass_freq,4,UINT32_MAX);field(next.lowpass_order,1,LOWPASS_ORDER);
    field(next.lowpass_on_load,1,1);field(next.lowpass_on_out,1,1);
    unsigned *rates[]={&next.freq_f,&next.freq_fslew,&next.freq_nslew,&next.freq_nslew_want,
        &next.rendering_to_n,&next.rendering_to_d,&next.rend_n,&next.rend_d,
        &next.freq_n,&next.freq_d,&next.freq_d_orig};
    for(auto v:rates)field(*v,4,UINT32_MAX);
    field(next.current_loaded,1,1);
    for(auto &v:next.current)signed32(v);for(auto &v:next.last)signed32(v);for(auto &v:next.delta)signed32(v);
    signed32(next.max_change);
    for(auto &row:next.msbuffer)for(auto &v:row)signed32(v);
    // last_sample_write is a signed guest tick coordinate, not host size_t.
    uint64_t tick=encode?uint64_t(int64_t(next.last_sample_write)):0;integer(tick,8);
    if(!encode){int64_t decoded=tick<=INT64_MAX?int64_t(tick):-1-int64_t(UINT64_MAX-tick);
        if(decoded<std::numeric_limits<Bits>::min()||decoded>std::numeric_limits<Bits>::max())ok=false;
        else next.last_sample_write=Bits(decoded);}
    field(next.msbuffer_o,2,2048);field(next.msbuffer_i,2,2048);field(next.enabled,1,1);
    if(!next.freq_n||!next.freq_d||!next.freq_d_orig||!next.freq_nslew||
       next.max_change<0||next.msbuffer_i>next.msbuffer_o||next.rend_n>2048||next.rendering_to_n>2048)ok=false;
    if(!ok||(!encode&&at!=bytes.size()))return false;
    // handler, name and list linkage copied from destination, never wire bytes.
    if(!encode&&install)channel=next;
    return true;
}
#endif
