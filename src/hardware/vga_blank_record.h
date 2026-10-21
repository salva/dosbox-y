#ifndef DOSBOX_VGA_BLANK_RECORD_H
#define DOSBOX_VGA_BLANK_RECORD_H
#include "vga_blank_geometry.h"
#include <cstdint>
#include <string>
struct VGA_BlankInputs {bool valid=false,enabled=false;uint64_t display=0,total=0,start=0,end=0;};
template<class Draw>
void VGA_ApplyBlankInputs(VGA_BlankInputs &owner,Draw &draw,const VGA_BlankInputs &next){
    draw.vblank_skip=next.valid?VGA_ResolveBlankGeometry(Bitu(next.display),Bitu(next.total),Bitu(next.start),Bitu(next.end),next.enabled).skip:0;
    owner=next;
}
static constexpr size_t VGA_BlankRecordSize=40;
template<class Draw>
bool VGA_BlankRecord(std::string &bytes,bool install,bool encode,VGA_BlankInputs &owner,Draw &draw){
    auto next=owner;
    if(!encode){
        if(bytes.size()!=40 || bytes.compare(0,4,"BG01") || uint8_t(bytes[4])>1 || uint8_t(bytes[5])>1 || bytes[6] || bytes[7])return false;
        next.valid=bytes[4]!=0;next.enabled=bytes[5]!=0;
        uint64_t *fields[]={&next.display,&next.total,&next.start,&next.end};
        for(unsigned n=0;n<4;++n){*fields[n]=0;for(unsigned i=0;i<8;++i)*fields[n]|=uint64_t(uint8_t(bytes[8+8*n+i]))<<(8*i);}
    }
    if(next.display>UINT32_MAX || next.total>UINT32_MAX || next.start>UINT32_MAX || next.end>UINT32_MAX)return false;
    if(!next.valid && (next.enabled || next.display || next.total || next.start || next.end))return false;
    if(next.valid && !next.total)return false;
    const Bitu skip=next.valid?VGA_ResolveBlankGeometry(Bitu(next.display),Bitu(next.total),Bitu(next.start),Bitu(next.end),next.enabled).skip:0;
    if(encode){
        if(draw.vblank_skip!=skip)return false;
        std::string out="BG01";out.push_back(char(next.valid));out.push_back(char(next.enabled));out.append(2,0);
        for(auto value:{next.display,next.total,next.start,next.end})for(unsigned i=0;i<8;++i)out.push_back(char(value>>(8*i)));
        bytes.swap(out);
    }else if(install)VGA_ApplyBlankInputs(owner,draw,next);
    return true;
}
#endif
