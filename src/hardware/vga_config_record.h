#ifndef DOSBOX_VGA_CONFIG_RECORD_H
#define DOSBOX_VGA_CONFIG_RECORD_H
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
// Logical VGA_Config, including derived masks: no padding or host pointers.
// All native-width and boolean checks finish before publication.
template<class Config>
bool VGA_ConfigRecord(std::string &bytes,bool install,bool encode,Config &config) {
    auto next=config;size_t at=4;bool ok=encode || (bytes.size()>=4 && bytes.compare(0,4,"VG02")==0);
    std::string out="VG02";
    auto field=[&](auto &v){
        using T=typename std::remove_reference<decltype(v)>::type;
        uint64_t raw=uint64_t(v);
        if(encode){for(unsigned i=0;i<8;++i)out.push_back(char(raw>>(8*i)));}
        else {
            if(at>bytes.size() || bytes.size()-at<8){ok=false;return;}
            raw=0;for(unsigned i=0;i<8;++i)raw|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);
            if(raw>uint64_t(std::numeric_limits<T>::max())){ok=false;return;}
            v=T(raw);
        }
    };
    field(next.display_start);field(next.real_start);field(next.retrace);
    field(next.scan_len);field(next.cursor_start);field(next.line_compare);
    field(next.chained);field(next.compatible_chain4);
    field(next.pel_panning);field(next.hlines_skip);field(next.bytes_skip);field(next.addr_shift);
    field(next.read_mode);field(next.write_mode);field(next.read_map_select);
    field(next.color_dont_care);field(next.color_compare);field(next.data_rotate);field(next.raster_op);
    field(next.full_bit_mask);field(next.full_map_mask);field(next.full_not_map_mask);
    field(next.full_set_reset);field(next.full_not_enable_set_reset);
    field(next.full_enable_set_reset);field(next.full_enable_and_set_reset);
    // Match the masks in VGA graphics-controller register writes. In
    // particular data_rotate feeds shifts in ModeOperation, not just storage.
    if(next.read_mode>1 || next.write_mode>3 || next.read_map_select>3 ||
       next.color_dont_care>15 || next.color_compare>15 ||
       next.data_rotate>7 || next.raster_op>3)return false;
    if(!ok || (!encode && at!=bytes.size()))return false;
    if(encode)bytes.swap(out);else if(install)config=next;
    return true;
}
#endif
