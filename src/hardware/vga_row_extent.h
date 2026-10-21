#ifndef DOSBOX_VGA_ROW_EXTENT_H
#define DOSBOX_VGA_ROW_EXTENT_H
#include "dosbox.h"
#include <string>
#include <limits>
// Initial, other-controller max scanline, integrated scale, or CRTC recipe.
// Multipliers are applied decisions, not inferred from newer raw registers.
struct VGA_RowExtentInputs {uint8_t source=0;Bitu count=0;bool doubled=false,mcga_text=false;};
inline Bitu VGA_ReconstructRowExtent(const VGA_RowExtentInputs &s) {
    if(!s.source)return 0;
    Bitu rows=s.source==3 ? (s.count & 0x1fu)+1u : s.count+1u;
    if(s.doubled)rows*=2;
    if(s.mcga_text)rows*=2;
    return rows;
}
template<class Draw>
void VGA_ApplyRowExtent(VGA_RowExtentInputs &effective,Draw &draw,const VGA_RowExtentInputs &next) {
    draw.address_line_total=VGA_ReconstructRowExtent(next);effective=next;
}
static constexpr size_t VGA_RowExtentRecordSize=16;
template<class Draw>
bool VGA_RowExtentRecord(std::string &bytes,bool install,bool encode,VGA_RowExtentInputs &effective,Draw &draw) {
    auto next=effective;uint64_t count=next.count;
    unsigned source=next.source,doubled=next.doubled,text=next.mcga_text;
    if(!encode){
        if(bytes.size()!=VGA_RowExtentRecordSize || bytes.compare(0,4,"RW01") || bytes[7])return false;
        source=uint8_t(bytes[4]);doubled=uint8_t(bytes[5]);text=uint8_t(bytes[6]);count=0;
        for(unsigned b=0;b<8;++b)count|=uint64_t(uint8_t(bytes[8+b]))<<(8*b);
    }
    if(source>3 || doubled>1 || text>1 || count>UINT32_MAX || count>uint64_t(std::numeric_limits<Bitu>::max()))return false;
    if(!source && (count || doubled || text))return false;
    if(source==3 && count>255)return false;
    // Reject wrap to zero before downstream division; no normalization.
    if(source!=3 && source && count>(UINT32_MAX/4)-1)return false;
    next={uint8_t(source),Bitu(count),bool(doubled),bool(text)};
    const Bitu rows=VGA_ReconstructRowExtent(next);
    if(encode){
        if(draw.address_line_total!=rows)return false;
        std::string out="RW01";out.push_back(char(source));out.push_back(char(doubled));out.push_back(char(text));out.push_back(0);
        for(unsigned b=0;b<8;++b)out.push_back(char(count>>(8*b)));
        bytes.swap(out);
    }else if(install)VGA_ApplyRowExtent(effective,draw,next);
    return true;
}
#endif
