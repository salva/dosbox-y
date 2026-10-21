#ifndef DOSBOX_VGA_TEXT_FRAME_RECORD_H
#define DOSBOX_VGA_TEXT_FRAME_RECORD_H
#include <cstdint>
#include <string>
#include <cmath>
#include <cstring>
#include <limits>
// Applied text-frame latches and horizontal-retrace filter history. The filter
// feeds future scanline VRAM addressing; it is not a native output buffer.
inline bool VGA_TextFrameRecord(std::string &bytes,bool install,bool encode,
                                uint32_t &blink_mask,uint8_t &background,float &retrace) {
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,
                  "retrace history requires binary32");
    uint32_t mask=blink_mask;uint8_t color=background;float filter=retrace;
    uint32_t bits=0;
    if(!encode){
        if(bytes.size()!=13 || bytes.compare(0,4,"TF02"))return false;
        mask=0;for(unsigned b=0;b<4;++b)mask|=uint32_t(uint8_t(bytes[4+b]))<<(8*b);
        color=uint8_t(bytes[8]);
        for(unsigned b=0;b<4;++b)bits|=uint32_t(uint8_t(bytes[9+b]))<<(8*b);
        std::memcpy(&filter,&bits,4);
    }
    if((mask!=0 && mask!=UINT32_MAX) || !std::isfinite(filter))return false;
    if(encode){
        std::string out="TF02";
        for(unsigned b=0;b<4;++b)out.push_back(char(mask>>(8*b)));
        out.push_back(char(color));
        std::memcpy(&bits,&filter,4);
        for(unsigned b=0;b<4;++b)out.push_back(char(bits>>(8*b)));
        bytes.swap(out);
    }else if(install){blink_mask=mask;background=color;retrace=filter;}
    return true;
}
#endif
