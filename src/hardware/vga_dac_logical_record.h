#ifndef DOSBOX_VGA_DAC_LOGICAL_RECORD_H
#define DOSBOX_VGA_DAC_LOGICAL_RECORD_H
#include "vga_applied_palette.h"
#include <string>
// DP02: logical DAC latches, in-flight write, deferred count and bounded applied
// color history. Host lookup tables are reconstructed separately, never payload.
constexpr size_t VGA_DacLogicalRecordSize=4+6+8+16+768+2+3+4+256*2*5;
template<class Dac>
bool VGA_DacLogicalRecord(std::string &bytes,bool install,bool encode,Dac &dac,
    unsigned char (&partial)[3],unsigned &deferred,VGA_AppliedPalette &applied) {
    if(!encode && (bytes.size()!=VGA_DacLogicalRecordSize || bytes.compare(0,4,"DP02")))return false;
    auto next=dac;auto colors=applied;unsigned char pending[3]{};
    unsigned count=deferred;size_t at=4;bool valid=true;std::string out="DP02";
    auto integer=[&](uint64_t v,unsigned n){
        if(encode){for(unsigned i=0;i<n;++i)out.push_back(char(v>>(8*i)));return v;}
        uint64_t result=0;for(unsigned i=0;i<n;++i)result|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);
        return result;
    };
    auto byte=[&](uint8_t &v){v=uint8_t(integer(v,1));};
    byte(next.bits);byte(next.pel_mask);byte(next.pel_index);byte(next.state);
    byte(next.write_index);byte(next.read_index);
    const auto first=integer(next.first_changed,8);
    if(first>256)valid=false;else next.first_changed=decltype(next.first_changed)(first);
    for(auto &v:next.combine)byte(v);
    for(auto &v:next.rgb){byte(v.red);byte(v.green);byte(v.blue);}
    byte(next.hidac_counter);byte(next.reg02);
    for(unsigned i=0;i<3;++i)pending[i]=uint8_t(integer(partial[i],1));
    count=unsigned(integer(count,4));
    for(auto bank:{colors.narrow,colors.wide})for(unsigned i=0;i<256;++i){
        auto &v=bank[i];byte(v.red);byte(v.green);byte(v.blue);
        const auto present=integer(v.valid,1),low=integer(v.low_depth,1);
        if(present>1 || low>1)valid=false;
        v.valid=present!=0;v.low_depth=low!=0;
        if(bank==colors.narrow && v.valid && !v.low_depth)valid=false;
    }
    if((next.bits!=6 && next.bits!=8) || next.pel_index>2 || next.state>1)valid=false;
    if(!valid)return false;
    if(encode){bytes.swap(out);return true;}
    if(install){dac=next;applied=colors;deferred=count;
        for(unsigned i=0;i<3;++i)partial[i]=pending[i];}
    return true;
}
// Native adapter reconstructs lookup tables after logical import; no render calls.
bool VGA_DacStateLogicalBytes(std::string &bytes,bool install,bool encode);
#endif
