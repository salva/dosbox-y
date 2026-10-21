#ifndef DOSBOX_RENDER_PROGRESS_RECORD_H
#define DOSBOX_RENDER_PROGRESS_RECORD_H
#include <cstdint>
#include <limits>
#include <string>
// Geometry is a destination capability guard, not a mode-setting request.
// This owns counters only, not dispatch identities or host output pointers.
template<class Counter>
bool RENDER_ProgressRecord(std::string &bytes,bool install,bool encode,
    Counter height,Counter in_height,Counter &in_line,Counter &out_line) {
    if(encode){
        std::string out="RG01";
        for(auto value:{uint64_t(height),uint64_t(in_height),uint64_t(in_line),uint64_t(out_line)})
            for(unsigned b=0;b<8;++b)out.push_back(char(value>>(8*b)));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=36 || bytes.compare(0,4,"RG01"))return false;
    uint64_t values[4]{};
    for(unsigned f=0;f<4;++f)for(unsigned b=0;b<8;++b)
        values[f]|=uint64_t(static_cast<unsigned char>(bytes[4+f*8+b]))<<(8*b);
    if(values[0]!=height || values[1]!=in_height ||
       values[2]>std::numeric_limits<Counter>::max() || values[3]>std::numeric_limits<Counter>::max())return false;
    // Preserve native counter values; the scaler's end-of-height branch is
    // meaningful and must not be normalized to an invented frame bound.
    if(install){in_line=Counter(values[2]);out_line=Counter(values[3]);}
    return true;
}
#endif
