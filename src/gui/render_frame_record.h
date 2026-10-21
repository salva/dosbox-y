#ifndef DOSBOX_RENDER_FRAME_RECORD_H
#define DOSBOX_RENDER_FRAME_RECORD_H
#include <cstdint>
#include <limits>
#include <string>
#include <functional>
// Mutable next-frame decisions, distinct from scaler identity/configuration.
template<class State>
bool RENDER_FrameRecord(std::string &bytes,bool install,bool encode,State &state) {
    const size_t count=sizeof(state.frameskip.hadSkip)/sizeof(state.frameskip.hadSkip[0]);
    if(encode){
        if(state.frameskip.index>=count)return false;
        std::string out="RF01";out.push_back(char(state.scale.clearCache));
        for(auto value:{uint64_t(state.frameskip.count),uint64_t(state.frameskip.max),uint64_t(state.frameskip.index)})
            for(unsigned b=0;b<8;++b)out.push_back(char(value>>(8*b)));
        for(auto value:state.frameskip.hadSkip)out.push_back(char(value));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=29+count || bytes.compare(0,4,"RF01") || static_cast<unsigned char>(bytes[4])>1)return false;
    uint64_t fields[3]{};
    for(unsigned f=0;f<3;++f)for(unsigned b=0;b<8;++b)
        fields[f]|=uint64_t(static_cast<unsigned char>(bytes[5+8*f+b]))<<(8*b);
    if(fields[0]>std::numeric_limits<decltype(state.frameskip.count)>::max() ||
       fields[1]>std::numeric_limits<decltype(state.frameskip.max)>::max() || fields[2]>=count)return false;
    if(install){
        state.scale.clearCache=bytes[4]!=0;
        state.frameskip.count=decltype(state.frameskip.count)(fields[0]);
        state.frameskip.max=decltype(state.frameskip.max)(fields[1]);
        state.frameskip.index=decltype(state.frameskip.index)(fields[2]);
        for(size_t i=0;i<count;++i)state.frameskip.hadSkip[i]=static_cast<unsigned char>(bytes[29+i]);
    }
    return true;
}
// Retain only frame-owned fields, never a snapshot of unrelated renderer pointers.
template<class State>
bool RENDER_PrepareFrameRecord(const std::string &bytes,State &state,std::function<bool()> &prepared) {
    auto next=state;auto copy=bytes;
    if(!RENDER_FrameRecord(copy,true,false,next))return false;
    const auto frameskip=next.frameskip;const bool clear=next.scale.clearCache;
    prepared=[&state,frameskip,clear](){
        state.frameskip=frameskip;state.scale.clearCache=clear;return true;
    };return true;
}
#endif
