#ifndef DOSBOX_VGA_BLANK_GEOMETRY_H
#define DOSBOX_VGA_BLANK_GEOMETRY_H
#include "dosbox.h"
// Resolved logical scan counts, independent of destination timing/backend state.
enum class VGA_BlankNotice {None,Wrap,Upper,Unsupported};
struct VGA_BlankGeometry {Bitu display_end,skip;VGA_BlankNotice notice;};
inline VGA_BlankGeometry VGA_ResolveBlankGeometry(Bitu display_end,Bitu total,
    Bitu start,Bitu end,bool enabled){
    VGA_BlankGeometry result={display_end,0,VGA_BlankNotice::None};
    if(enabled && start<total){
        if(end>total){
            result.skip=end&0x7f;
            if((end&0x7f)==1)result.skip=0;
            if(start<result.display_end)result.display_end=start;
            result.notice=VGA_BlankNotice::Wrap;
        }else if(start<=1){
            result.skip=end;result.notice=VGA_BlankNotice::Upper;
        }else if(start<result.display_end){
            if(end<result.display_end)result.notice=VGA_BlankNotice::Unsupported;
            else result.display_end=start;
        }
        // Exact original unsigned subtraction; no clipping/normalization.
        result.display_end-=result.skip;
    }
    return result;
}
#endif
