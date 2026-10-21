#ifndef DOSBOX_VGA_WRITE_VISIBILITY_RECORD_H
#define DOSBOX_VGA_WRITE_VISIBILITY_RECORD_H
#include "vga_write_visibility.h"
#include <string>
#include <limits>
struct VGA_WriteVisibilityInputs {
    bool applied=false,egavga=false,planar=false;
    uint64_t address=0,stride=0,split=0,height=0,rows=0;
};
inline VGA_WriteVisibility VGA_RebuildWriteVisibility(const VGA_WriteVisibilityInputs &in){
    if(!in.applied)return {0,0};
    return VGA_ResolveWriteVisibility(in.egavga,in.planar,Bitu(in.address),Bitu(in.stride),Bitu(in.split),Bitu(in.height),Bitu(in.rows));
}
template<class Draw>
void VGA_ApplyWriteVisibility(VGA_WriteVisibilityInputs &owner,Draw &draw,const VGA_WriteVisibilityInputs &in){
    const auto range=VGA_RebuildWriteVisibility(in);
    draw.draw_base_planar=range.base;draw.draw_base_size=range.size;owner=in;
}
static constexpr size_t VGA_WriteVisibilityRecordSize=48;
template<class Draw>
bool VGA_WriteVisibilityRecord(std::string &bytes,bool install,bool encode,VGA_WriteVisibilityInputs &owner,Draw &draw){
    auto next=owner;
    if(!encode){
        if(bytes.size()!=48 || bytes.compare(0,4,"WV01") || uint8_t(bytes[4])>1 || uint8_t(bytes[5])>1 || uint8_t(bytes[6])>1 || bytes[7])return false;
        next.applied=bytes[4]!=0;next.egavga=bytes[5]!=0;next.planar=bytes[6]!=0;
        uint64_t *fields[]={&next.address,&next.stride,&next.split,&next.height,&next.rows};
        for(unsigned n=0;n<5;++n){*fields[n]=0;for(unsigned i=0;i<8;++i)*fields[n]|=uint64_t(uint8_t(bytes[8+8*n+i]))<<(8*i);}
    }
    for(auto n:{next.address,next.stride,next.split,next.height,next.rows})if(n>std::numeric_limits<Bitu>::max())return false;
    if(!next.applied && (next.egavga || next.planar || next.address || next.stride || next.split || next.height || next.rows))return false;
    // Unconditional catch-all has no address/count/unit dependencies.
    if(next.applied && !next.egavga && (next.planar || next.address || next.stride || next.split || next.height || next.rows))return false;
    if(next.egavga && (!next.applied || !next.rows))return false;
    const auto range=VGA_RebuildWriteVisibility(next);
    if(encode){
        if(draw.draw_base_planar!=range.base || draw.draw_base_size!=range.size)return false;
        std::string out="WV01";out.push_back(char(next.applied));out.push_back(char(next.egavga));out.push_back(char(next.planar));out.push_back(0);
        for(auto n:{next.address,next.stride,next.split,next.height,next.rows})for(unsigned i=0;i<8;++i)out.push_back(char(n>>(8*i)));
        bytes.swap(out);
    }else if(install)VGA_ApplyWriteVisibility(owner,draw,next);
    return true;
}
#endif
