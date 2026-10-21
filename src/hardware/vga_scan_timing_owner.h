#ifndef DOSBOX_VGA_SCAN_TIMING_OWNER_H
#define DOSBOX_VGA_SCAN_TIMING_OWNER_H
#include "vga_timing_reconstruction.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
// Effective inputs latched where setup applies them. Raw CRTC may already be
// newer; neither current registers nor the pending resize flag is authority here.
struct VGA_ScanTimingInputs {
    double clock=0;
    std::array<uint64_t,9> counts{};
    bool valid=false;
    double vertical_rate=0;
    bool vertical_valid=false;
    uint64_t display_lines=0;
    bool display_valid=false;
    double line_clock=0;
    uint64_t line_total=0;
    bool line_valid=false;
    // No assignment yet means the zero-initialized machine value, not a
    // destination-owned delay. EGA/VGA setup intentionally leaves this alone.
    bool horizontal_applied=false;
    double horizontal_clock=0;
    uint64_t horizontal_count=0;
};
template<class Delay,class Count>
void VGA_ApplyScanTiming(VGA_ScanTimingInputs &effective,Delay &delay,double clock,
    Count ht,Count hb,Count he,Count hr,Count hre,Count vb,Count ve,Count vr,Count vre) {
    VGA_ReconstructScanTiming(delay,clock,ht,hb,he,hr,hre,vb,ve,vr,vre);
    effective.clock=clock;
    effective.counts={{uint64_t(ht),uint64_t(hb),uint64_t(he),uint64_t(hr),uint64_t(hre),
        uint64_t(vb),uint64_t(ve),uint64_t(vr),uint64_t(vre)}};
    effective.valid=true;
}
// Only the fps-changed branch commits vertical rate. Near-equal later setup
// intentionally retains the older period; do not infer it from scan clock/counts.
template<class Delay>
void VGA_ApplyVerticalRate(VGA_ScanTimingInputs &effective,Delay &delay,double fps) {
    delay.vtotal=1000.0/fps;
    effective.vertical_rate=fps;effective.vertical_valid=true;
}
// Display end is committed after blank clipping; the line delay is committed
// at setup completion. Keep each effective input at its own assignment boundary.
template<class Delay,class Count>
void VGA_ApplyDisplayEnd(VGA_ScanTimingInputs &effective,Delay &delay,Count lines) {
    delay.vdend=lines*delay.htotal;
    effective.display_lines=uint64_t(lines);effective.display_valid=true;
}
template<class Delay>
void VGA_ApplyLineDelay(VGA_ScanTimingInputs &effective,Delay &delay) {
    delay.singleline_delay=(float)delay.htotal;
    effective.line_clock=effective.clock;effective.line_total=effective.counts[0];
    effective.line_valid=effective.valid;
}
template<class Delay,class Count>
void VGA_ApplyHorizontalEnd(VGA_ScanTimingInputs &effective,Delay &delay,Count count,double clock) {
    delay.hdend=count*1000.0/clock;
    effective.horizontal_count=uint64_t(count);effective.horizontal_clock=clock;
    effective.horizontal_applied=true;
}
static constexpr size_t VGA_ScanTimingRecordSize=133;
// TS04 is only effective scan timing, not full VGA mode/profile qualification.
// No epoch/counter/register/event/backend mutation; install rebuilds derived delays.
template<class Delay>
bool VGA_ScanTimingRecord(std::string &bytes,bool install,bool encode,
    VGA_ScanTimingInputs &effective,Delay &delay) {
    VGA_ScanTimingInputs next=effective;
    if(!encode){
        if(bytes.size()!=VGA_ScanTimingRecordSize || bytes.compare(0,4,"TS04"))return false;
        uint64_t bits=0;
        for(unsigned b=0;b<8;++b)bits|=uint64_t(uint8_t(bytes[4+b]))<<(8*b);
        std::memcpy(&next.clock,&bits,8);
        for(unsigned f=0;f<9;++f){next.counts[f]=0;
            for(unsigned b=0;b<8;++b)next.counts[f]|=uint64_t(uint8_t(bytes[12+8*f+b]))<<(8*b);}
        bits=0;
        for(unsigned b=0;b<8;++b)bits|=uint64_t(uint8_t(bytes[84+b]))<<(8*b);
        std::memcpy(&next.vertical_rate,&bits,8);
        for(unsigned f=0;f<3;++f){uint64_t raw=0;
            for(unsigned b=0;b<8;++b)raw|=uint64_t(uint8_t(bytes[92+8*f+b]))<<(8*b);
            if(f==0)next.display_lines=raw;
            else if(f==1)std::memcpy(&next.line_clock,&raw,8);
            else next.line_total=raw;
        }
        if(uint8_t(bytes[116])>1)return false;
        next.horizontal_applied=bytes[116]!=0;
        bits=0;for(unsigned b=0;b<8;++b)bits|=uint64_t(uint8_t(bytes[117+b]))<<(8*b);
        std::memcpy(&next.horizontal_clock,&bits,8);
        next.horizontal_count=0;
        for(unsigned b=0;b<8;++b)next.horizontal_count|=uint64_t(uint8_t(bytes[125+b]))<<(8*b);
        next.display_valid=next.line_valid=true;
        next.vertical_valid=true;next.valid=true;
    }
    // Bound the resolved count domain, not native delay bytes. Broad enough for
    // existing 32-bit timing calculations; no ordering assumption on wrapped ends.
    if(!next.valid || !next.vertical_valid || !next.display_valid || !next.line_valid ||
       next.display_lines>UINT32_MAX || !next.line_total || next.line_total>UINT32_MAX ||
       !std::isfinite(next.line_clock) || next.line_clock<=0 || !std::isfinite(next.vertical_rate) || next.vertical_rate<=0 || !std::isfinite(next.clock) || next.clock<=0 || !next.counts[0])return false;
    for(auto n:next.counts)if(n>UINT32_MAX)return false;
    if(next.horizontal_applied){
        if(!std::isfinite(next.horizontal_clock) || next.horizontal_clock<=0 ||
           next.horizontal_count>UINT32_MAX)return false;
    }else if(next.horizontal_clock!=0 || next.horizontal_count!=0)return false;
    const auto &n=next.counts;
    Delay staged=delay;
    VGA_ReconstructScanTiming(staged,next.clock,n[0],n[1],n[2],n[3],n[4],n[5],n[6],n[7],n[8]);
    staged.hdend=next.horizontal_applied?next.horizontal_count*1000.0/next.horizontal_clock:0.0;
    if(!std::isfinite(staged.hdend))return false;
    staged.vdend=next.display_lines*staged.htotal;
    staged.singleline_delay=(float)(next.line_total*1000.0/next.line_clock);
    if(!std::isfinite(staged.vdend) || !std::isfinite(staged.singleline_delay))return false;
    staged.vtotal=1000.0/next.vertical_rate;
    if(!std::isfinite(staged.vtotal))return false;
    for(double d:{staged.htotal,staged.hblkstart,staged.hblkend,staged.hrstart,staged.hrend,
        staged.vblkstart,staged.vblkend,staged.vrstart,staged.vrend})if(!std::isfinite(d))return false;
    if(encode){
        std::string out="TS04";uint64_t bits=0;std::memcpy(&bits,&next.clock,8);
        for(unsigned b=0;b<8;++b)out.push_back(char(bits>>(8*b)));
        for(auto n:next.counts)for(unsigned b=0;b<8;++b)out.push_back(char(n>>(8*b)));
        std::memcpy(&bits,&next.vertical_rate,8);
        for(unsigned b=0;b<8;++b)out.push_back(char(bits>>(8*b)));
        uint64_t line_bits=0;std::memcpy(&line_bits,&next.line_clock,8);
        for(auto raw:{next.display_lines,line_bits,next.line_total})
            for(unsigned b=0;b<8;++b)out.push_back(char(raw>>(8*b)));
        out.push_back(char(next.horizontal_applied));
        uint64_t horizontal_bits=0;std::memcpy(&horizontal_bits,&next.horizontal_clock,8);
        for(auto raw:{horizontal_bits,next.horizontal_count})
            for(unsigned b=0;b<8;++b)out.push_back(char(raw>>(8*b)));
        bytes.swap(out);return true;
    }
    if(install){delay=staged;effective=next;}
    return true;
}
#endif
