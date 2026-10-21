#ifndef DOSBOX_VGA_TEXT_OWNER_RECORD_H
#define DOSBOX_VGA_TEXT_OWNER_RECORD_H
#include "vga_text_recurrence.h"
// Logical feedback left by a selected producer. Coordinates describe source
// arithmetic, not the destination pixel layout; scratch cannot recover them.
struct VGA_TextOwnerState {
    bool valid=false,uniform=false;
    unsigned width=0,period=1;
    uint32_t pixel=0;
    VGA_TextFeedback feedback;
};
inline bool VGA_TextOwnerRecord(std::string &bytes,bool install,bool encode,
                                VGA_TextOwnerState &state) {
    auto next=state;
    if(encode){
        // Canonical inactive fields are not compatibility requirements.
        if(!next.valid){next.width=0;next.feedback=VGA_TextFeedback{};}
        if(!next.uniform){next.period=1;next.pixel=0;}
    }else{
        if(bytes.size()!=24 || bytes.compare(0,4,"VH02"))return false;
        if(uint8_t(bytes[4])>1 || uint8_t(bytes[5])>1)return false;
        next.valid=bytes[4];next.uniform=bytes[5];
        size_t at=6;
        auto word=[&](){uint32_t value=0;for(unsigned b=0;b<4;++b)value|=uint32_t(uint8_t(bytes[at++]))<<(8*b);return value;};
        next.width=word();next.period=word();next.pixel=word();
        for(unsigned c=0;c<4;++c)next.feedback.source_shifts[c]=uint8_t(bytes[at++]);
        next.feedback.nibble=uint8_t(bytes[at++]);
        if(bytes[at]!=0)return false;
    }
    const unsigned canonical[4]={16,8,0,24};uint8_t checked=0;
    if(next.feedback.nibble>15 ||
       !VGA_TextSourceByte(0,0,next.feedback.source_shifts,canonical,checked) ||
       (next.valid && (!next.width || next.width>65536)) ||
       (!next.valid && (next.width || next.feedback.nibble ||
         next.feedback.source_shifts[0]!=16 || next.feedback.source_shifts[1]!=8 ||
         next.feedback.source_shifts[2]!=0 || next.feedback.source_shifts[3]!=24)) ||
       (next.period!=1 && next.period!=2 && next.period!=4) ||
       (!next.uniform && (next.period!=1 || next.pixel)) ||
       (next.period==1 && next.pixel>255) || (next.period==2 && next.pixel>65535) ||
       (next.valid && next.uniform))return false;
    if(encode){
        std::string out="VH02";out.push_back(char(next.valid));out.push_back(char(next.uniform));
        for(uint32_t value:{uint32_t(next.width),uint32_t(next.period),next.pixel})
            for(unsigned b=0;b<4;++b)out.push_back(char(value>>(8*b)));
        for(unsigned shift:next.feedback.source_shifts)out.push_back(char(shift));
        out.push_back(char(next.feedback.nibble));out.push_back(0);bytes.swap(out);
    }else if(install)state=next;
    return true;
}
#endif
