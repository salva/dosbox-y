#ifndef DOSBOX_VGA_SPLIT_COMPARE_H
#define DOSBOX_VGA_SPLIT_COMPARE_H
#include "dosbox.h"
// Exact native unsigned arithmetic, including blank-skip underflow interpreted
// as negative by existing raster consumers. Do not clamp/normalize it.
inline Bitu VGA_ResolveSplitCompare(Bitu compare,Bitu render_max,bool s3,
                                    bool interlaced,Bitu blank_skip) {
    Bitu split=(compare+1)/render_max;
    if(s3){if(compare==0)split=0;if(interlaced)split*=2;}
    return split-blank_skip;
}
// Source0 is initial state,1 non-EGAVGA setup sentinel,2 applied line latch.
struct VGA_SplitCompareInputs {
    uint8_t source=0;
    bool s3=false,interlaced=false;
    Bitu compare=0,render_max=0,blank_skip=0;
};
inline Bitu VGA_ReconstructSplitCompare(const VGA_SplitCompareInputs &s) {
    return s.source==0 ? 0 : (s.source==1 ? Bitu(0x10000) :
        VGA_ResolveSplitCompare(s.compare,s.render_max,s.s3,s.interlaced,s.blank_skip));
}
template<class Draw>
void VGA_ApplySplitCompare(VGA_SplitCompareInputs &effective,Draw &draw,
                          const VGA_SplitCompareInputs &next) {
    draw.split_line=VGA_ReconstructSplitCompare(next);effective=next;
}
#endif
