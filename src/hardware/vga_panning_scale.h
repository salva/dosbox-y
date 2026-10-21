#ifndef DOSBOX_VGA_PANNING_SCALE_H
#define DOSBOX_VGA_PANNING_SCALE_H
#include "dosbox.h"
#include <string>
// Semantic applied vertical-address branch, not a native mode ordinal. MCGA
// VGA exits before the linear branch and deliberately retains Reset scale0.
enum class VGA_PanningSource:uint8_t {Reset=0,Planar=1,Linear=2,Packed=3,Pc98=4,Text=5};
inline Bitu VGA_ReconstructPanningScale(VGA_PanningSource source){
    switch(source){
    case VGA_PanningSource::Planar:case VGA_PanningSource::Linear:
    case VGA_PanningSource::Packed:return 4;
    case VGA_PanningSource::Pc98:case VGA_PanningSource::Text:return 2;
    default:return 0;
    }
}
template<class Draw>
void VGA_ApplyPanningScale(VGA_PanningSource &effective,Draw &draw,VGA_PanningSource source){
    draw.byte_panning_shift=VGA_ReconstructPanningScale(source);effective=source;
}
static constexpr size_t VGA_PanningScaleRecordSize=8;
template<class Draw>
bool VGA_PanningScaleRecord(std::string &bytes,bool install,bool encode,
                           VGA_PanningSource &effective,Draw &draw){
    unsigned source=unsigned(effective);
    if(!encode){
        if(bytes.size()!=8 || bytes.compare(0,4,"BP01") || bytes[5] || bytes[6] || bytes[7])return false;
        source=uint8_t(bytes[4]);
    }
    if(source>5)return false;
    const auto next=VGA_PanningSource(source);
    if(encode){
        if(draw.byte_panning_shift!=VGA_ReconstructPanningScale(next))return false;
        std::string out="BP01";out.push_back(char(source));out.append(3,0);bytes.swap(out);
    }else if(install)VGA_ApplyPanningScale(effective,draw,next);
    return true;
}
#endif
