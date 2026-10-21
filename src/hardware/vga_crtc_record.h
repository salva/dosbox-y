#ifndef DOSBOX_VGA_CRTC_RECORD_H
#define DOSBOX_VGA_CRTC_RECORD_H
#include <string>
#include <cstdint>
constexpr size_t VGA_CrtcRecordSize=31;
// Raw controller registers and write-protection latch, not derived timing.
template<class Crtc>
bool VGA_CrtcRecord(std::string &bytes,bool install,bool encode,Crtc &crtc){
    if(encode){
        std::string out="VR01";
        out.push_back(char(crtc.horizontal_total));
        out.push_back(char(crtc.horizontal_display_end));
        out.push_back(char(crtc.start_horizontal_blanking));
        out.push_back(char(crtc.end_horizontal_blanking));
        out.push_back(char(crtc.start_horizontal_retrace));
        out.push_back(char(crtc.end_horizontal_retrace));
        out.push_back(char(crtc.vertical_total));
        out.push_back(char(crtc.overflow));
        out.push_back(char(crtc.preset_row_scan));
        out.push_back(char(crtc.maximum_scan_line));
        out.push_back(char(crtc.cursor_start));
        out.push_back(char(crtc.cursor_end));
        out.push_back(char(crtc.start_address_high));
        out.push_back(char(crtc.start_address_low));
        out.push_back(char(crtc.cursor_location_high));
        out.push_back(char(crtc.cursor_location_low));
        out.push_back(char(crtc.vertical_retrace_start));
        out.push_back(char(crtc.vertical_retrace_end));
        out.push_back(char(crtc.vertical_display_end));
        out.push_back(char(crtc.offset));
        out.push_back(char(crtc.underline_location));
        out.push_back(char(crtc.start_vertical_blanking));
        out.push_back(char(crtc.end_vertical_blanking));
        out.push_back(char(crtc.mode_control));
        out.push_back(char(crtc.line_compare));
        out.push_back(char(crtc.index));
        out.push_back(char(crtc.read_only));bytes.swap(out);return true;
    }
    if(bytes.size()!=VGA_CrtcRecordSize || bytes.compare(0,4,"VR01") ||
       static_cast<unsigned char>(bytes[30])>1)return false;
    if(install){
        auto next=crtc;
        next.horizontal_total=static_cast<unsigned char>(bytes[4]);
        next.horizontal_display_end=static_cast<unsigned char>(bytes[5]);
        next.start_horizontal_blanking=static_cast<unsigned char>(bytes[6]);
        next.end_horizontal_blanking=static_cast<unsigned char>(bytes[7]);
        next.start_horizontal_retrace=static_cast<unsigned char>(bytes[8]);
        next.end_horizontal_retrace=static_cast<unsigned char>(bytes[9]);
        next.vertical_total=static_cast<unsigned char>(bytes[10]);
        next.overflow=static_cast<unsigned char>(bytes[11]);
        next.preset_row_scan=static_cast<unsigned char>(bytes[12]);
        next.maximum_scan_line=static_cast<unsigned char>(bytes[13]);
        next.cursor_start=static_cast<unsigned char>(bytes[14]);
        next.cursor_end=static_cast<unsigned char>(bytes[15]);
        next.start_address_high=static_cast<unsigned char>(bytes[16]);
        next.start_address_low=static_cast<unsigned char>(bytes[17]);
        next.cursor_location_high=static_cast<unsigned char>(bytes[18]);
        next.cursor_location_low=static_cast<unsigned char>(bytes[19]);
        next.vertical_retrace_start=static_cast<unsigned char>(bytes[20]);
        next.vertical_retrace_end=static_cast<unsigned char>(bytes[21]);
        next.vertical_display_end=static_cast<unsigned char>(bytes[22]);
        next.offset=static_cast<unsigned char>(bytes[23]);
        next.underline_location=static_cast<unsigned char>(bytes[24]);
        next.start_vertical_blanking=static_cast<unsigned char>(bytes[25]);
        next.end_vertical_blanking=static_cast<unsigned char>(bytes[26]);
        next.mode_control=static_cast<unsigned char>(bytes[27]);
        next.line_compare=static_cast<unsigned char>(bytes[28]);
        next.index=static_cast<unsigned char>(bytes[29]);
        next.read_only=bytes[30]!=0;crtc=next;
    }
    return true;
}
#endif
