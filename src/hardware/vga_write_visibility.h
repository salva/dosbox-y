#ifndef DOSBOX_VGA_WRITE_VISIBILITY_H
#define DOSBOX_VGA_WRITE_VISIBILITY_H
#include "dosbox.h"
struct VGA_WriteVisibility {unsigned int base,size;};
// Counts are the applied frame-start inputs, not the advancing raster address.
// Preserve native unsigned wrap, split comparison and rounding order exactly.
inline VGA_WriteVisibility VGA_ResolveWriteVisibility(bool egavga,bool planar_units,
    Bitu address,Bitu stride,Bitu split,Bitu height,Bitu rows){
    if(!egavga)return {0,0xffffffffu};
    VGA_WriteVisibility result;
    if(split<height){
        result.base=0;
        result.size=address+stride*((split+rows-1)/rows);
    }else{
        result.base=address;
        result.size=stride*((height+rows-1)/rows);
    }
    if(planar_units){result.base>>=2;result.size>>=2;}
    return result;
}
#endif
