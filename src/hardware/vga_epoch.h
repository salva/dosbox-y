#ifndef DOSBOX_VGA_EPOCH_H
#define DOSBOX_VGA_EPOCH_H
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
// Native vertical scheduling epoch only. Not a complete VGA file payload.
inline bool VGA_EpochRecord(std::string &bytes, bool install, bool encode,
                            double &fps, double &base, int &frames) {
    static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,
                  "VGA epoch requires binary64");
    double next_fps=fps,next_base=base;
    int next_frames=frames;
    std::string out;
    if(encode) {
        if(!std::isfinite(fps) || fps<=0 || !std::isfinite(base) || frames<0)
            return false;
        out="VE01";
        for(double value : {fps,base}) {
            uint64_t bits=0;std::memcpy(&bits,&value,8);
            for(unsigned i=0;i<8;++i)out.push_back(char(bits>>(8*i)));
        }
        const uint32_t count=uint32_t(frames);
        for(unsigned i=0;i<4;++i)out.push_back(char(count>>(8*i)));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=24 || bytes.compare(0,4,"VE01")!=0)return false;
    size_t at=4;
    for(double *value : {&next_fps,&next_base}) {
        uint64_t bits=0;
        for(unsigned i=0;i<8;++i)bits|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);
        std::memcpy(value,&bits,8);
    }
    uint32_t count=0;
    for(unsigned i=0;i<4;++i)count|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);
    if(!std::isfinite(next_fps) || next_fps<=0 || !std::isfinite(next_base) ||
       count>uint32_t(std::numeric_limits<int>::max()))return false;
    next_frames=int(count);
    if(install){fps=next_fps;base=next_base;frames=next_frames;}
    return true;
}
#endif
