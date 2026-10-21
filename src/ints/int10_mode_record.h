#ifndef DOSBOX_INT10_MODE_RECORD_H
#define DOSBOX_INT10_MODE_RECORD_H
#include "../hardware/vga_addressing_record.h"
#include <type_traits>
// Selected BIOS mode descriptor is logical state (including user-edited values).
// Native modelist address is reconstructed, never persisted. No BIOS/register
// replay. This does not describe the complete mutable mode tables.
static constexpr size_t INT10_ModeRecordSize=4+1+2+1+15*8;
inline bool INT10_ModeRecord(std::string &bytes,bool install,bool encode,
                            VideoModeBlock &mode,bool &present) {
    auto next=mode;bool next_present=present;size_t at=4;
    if(!encode && (bytes.size()!=INT10_ModeRecordSize || bytes.compare(0,4,"BM01")))return false;
    std::string out="BM01";bool ok=true;
    auto field=[&](auto &v,unsigned width){
        using T=typename std::remove_reference<decltype(v)>::type;
        uint64_t raw=uint64_t(v);
        if(encode){for(unsigned b=0;b<width;++b)out.push_back(char(raw>>(8*b)));}
        else {raw=0;for(unsigned b=0;b<width;++b)raw|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*b);
            if(raw>uint64_t(std::numeric_limits<T>::max()))ok=false;else v=T(raw);}
    };
    field(next_present,1);field(next.mode,2);
    uint8_t type=encode?VGA_AddressModeId(next.type):0;
    field(type,1);
    if(encode && !type)return false;
    if(!encode && !VGA_AddressModeDecode(type,next.type))return false;
    field(next.swidth,8);field(next.sheight,8);field(next.twidth,8);field(next.theight,8);
    field(next.cwidth,8);field(next.cheight,8);field(next.ptotal,8);field(next.pstart,8);
    field(next.plength,8);field(next.htotal,8);field(next.vtotal,8);
    field(next.hdispend,8);field(next.vdispend,8);field(next.special,8);field(next.pitch,8);
    // Fifteen native-width fields, encoded without structure padding.
    if(!ok)return false;
    if(encode)bytes.swap(out);else if(install){mode=next;present=next_present;}
    return true;
}
#endif
