#ifndef DOSBOX_VGA_DRAW_PROGRESS_H
#define DOSBOX_VGA_DRAW_PROGRESS_H
#include <cstdint>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>
// Runtime progress within an unchanged native draw configuration. Fonts, pointers,
// mode configuration and host render ownership are deliberately not transported.
template<class Draw>
bool VGA_DrawProgressRecord(std::string &bytes,bool install,bool encode,Draw &draw) {
    auto next=draw;
    std::string out="VD08";
    size_t at=4;
    bool ok=encode || (bytes.size()>=4 && bytes.compare(0,4,"VD08")==0);
    auto integer=[&](uint64_t &value,unsigned width) {
        if(encode)for(unsigned i=0;i<width;++i)out.push_back(char(value>>(8*i)));
        else {
            if(at>bytes.size() || width>bytes.size()-at){ok=false;return;}
            value=0;
            for(unsigned i=0;i<width;++i)value|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);
        }
    };
    auto scalar=[&](auto &value,bool configuration) {
        using T=typename std::remove_reference<decltype(value)>::type;
        uint64_t raw=uint64_t(value);
        integer(raw,8);
        if(!configuration && raw>uint64_t(std::numeric_limits<T>::max()))ok=false;
        if(configuration) {if(raw!=uint64_t(value))ok=false;}
        else value=T(raw);
    };
    auto real=[&](auto &value,bool configuration) {
        using T=typename std::remove_reference<decltype(value)>::type;
        static_assert(sizeof(T)==4 || sizeof(T)==8,"draw floating width");
        uint64_t raw=0;
        // Numeric conversion through binary64 avoids host-endian partial copies.
        double d=double(value);std::memcpy(&raw,&d,8);integer(raw,8);
        double decoded=0;std::memcpy(&decoded,&raw,8);
        if(!std::isfinite(decoded) || double(T(decoded))!=decoded)ok=false;
        if(configuration){if(decoded!=d)ok=false;}
        else value=T(decoded);
    };
    // Changes to these alter frame completion, addressing or event scheduling.
    scalar(next.mode,true);
    // Pending resize is an in-flight event suppression latch, not configuration.
    scalar(next.resizing,false);scalar(next.blocks,false);
    scalar(next.vblank_skip,true);scalar(next.byte_panning_shift,true);
    scalar(next.blinking,false);
    if(next.blinking>1)ok=false;scalar(next.char9dot,false);
    scalar(next.vga_override,true);scalar(next.modeswitch_set,true);
    scalar(next.doublescan_set,true);scalar(next.doublescan_effect,true);
    scalar(next.char9_set,true);
    scalar(next.draw_base_planar,true);scalar(next.draw_base_size,true);
    scalar(next.monochrome_pal,true);scalar(next.monochrome_bright,true);
    real(next.screen_ratio,true);
    // clock/oscclock are debugger-only setup mirrors, not scheduling inputs.
    // TS04 owns the applied timing clock. Do not persist or compare diagnostic
    // mirrors; destination diagnostics remain local until its next setup.
    real(next.delay.hrstart,true);real(next.delay.hrend,true);
    real(next.delay.hblkstart,true);real(next.delay.hblkend,true);
    real(next.delay.vblkstart,true);real(next.delay.vblkend,true);
    real(next.delay.hdend,true);
    scalar(next.lines_total,true);scalar(next.address_line_total,true);
    scalar(next.address_add,true);scalar(next.split_line,true);
    scalar(next.width,false);scalar(next.height,true);scalar(next.bpp,true);
    scalar(next.render_max,true);scalar(next.line_length,true);
    // Applied address-wrap latches can survive mode/register changes and are
    // independent on the integrated frame path. They are logical addressing
    // state, not geometry inferred from current setup or destination resources.
    scalar(next.linear_mask,false);scalar(next.planar_mask,false);
    auto wrap_mask=[](uint64_t mask){
        return mask<=UINT32_MAX && (mask & (mask+1))==0;
    };
    if(!wrap_mask(uint64_t(next.linear_mask)) ||
       !wrap_mask(uint64_t(next.planar_mask)))ok=false;
    real(next.delay.singleline_delay,true);real(next.delay.vtotal,true);
    real(next.delay.vdend,true);real(next.delay.vrstart,true);real(next.delay.vrend,true);
    real(next.delay.htotal,true);
    scalar(next.address,false);scalar(next.address_line,false);
    scalar(next.lines_done,false);scalar(next.hsync_events,false);
    scalar(next.panning,false);scalar(next.bytes_skip,false);
    scalar(next.render_step,false);
    scalar(next.must_draw_again,false);scalar(next.must_complete_frame,false);
    scalar(next.vret_triggered,false);
    scalar(next.has_split,false);scalar(next.blink,false);
    scalar(next.cursor.sline,false);scalar(next.cursor.eline,false);
    scalar(next.cursor.delay,false);scalar(next.cursor.enabled,false);
    scalar(next.cursor.address,false);scalar(next.cursor.count,false);
    scalar(next.cursor.blinkon,false);
    real(next.delay.framestart,false);
    if(next.lines_done>next.lines_total || !next.address_line_total ||
       next.address_line>=next.address_line_total)ok=false;
    if(!encode && at!=bytes.size())ok=false;
    if(!ok)return false;
    if(encode){bytes.swap(out);return true;}
    if(install)draw=next;
    return true;
}
#endif
