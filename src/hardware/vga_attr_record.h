#ifndef DOSBOX_VGA_ATTR_RECORD_H
#define DOSBOX_VGA_ATTR_RECORD_H
#include <cstdint>
#include <string>
constexpr size_t VGA_AttrRecordSize=28;
// Raw attribute-controller registers; derived palette/mapping state is owned
// separately. Never replay port writes or normalize hardware register bits.
template<class Attr>
bool VGA_AttrRecord(std::string &bytes,bool install,bool encode,Attr &attr,bool &data_phase) {
    if(encode){
        std::string out="VA02";
        for(auto value:attr.palette)out.push_back(char(value));
        for(auto value:{attr.mode_control,attr.horizontal_pel_panning,attr.overscan_color,
                       attr.color_plane_enable,attr.color_select,attr.index,attr.disabled})
            out.push_back(char(value));
        out.push_back(char(data_phase));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=VGA_AttrRecordSize || bytes.compare(0,4,"VA02"))return false;
    if(static_cast<unsigned char>(bytes[27])>1)return false;
    if(install){
        auto next=attr;size_t at=4;
        for(auto &value:next.palette)value=static_cast<unsigned char>(bytes[at++]);
        next.mode_control=static_cast<unsigned char>(bytes[at++]);
        next.horizontal_pel_panning=static_cast<unsigned char>(bytes[at++]);
        next.overscan_color=static_cast<unsigned char>(bytes[at++]);
        next.color_plane_enable=static_cast<unsigned char>(bytes[at++]);
        next.color_select=static_cast<unsigned char>(bytes[at++]);
        next.index=static_cast<unsigned char>(bytes[at++]);
        next.disabled=static_cast<unsigned char>(bytes[at++]);
        attr=next;data_phase=bytes[27]!=0;
    }
    return true;
}
#endif
