#ifndef DOSBOX_VGA_FRAME_MASK_H
#define DOSBOX_VGA_FRAME_MASK_H
#include "dosbox.h"
#include "vga.h"
// Frame-start masking is NOT the SetupDrawing mask policy. Some modes retain
// the prior applied mask; M_VGA's 256K wrap is not clipped to installed VRAM.
inline Bitu VGA_ResolveFrameMask(Bitu previous,Bitu memory_mask,VGAModes mode,
    MachineType model,bool integrated,bool compatible,bool no_svga,bool tseng,
    bool incolor,uint8_t attr_mode,uint8_t gfx_mode){
    if(integrated)return memory_mask;
    const bool egavga=model==MCH_EGA || model==MCH_VGA;
    const bool text=mode==M_TEXT || mode==M_TANDY_TEXT || mode==M_HERC_TEXT;
    if(mode==M_EGA || mode==M_LIN4)
        return compatible || no_svga ? memory_mask&0x3ffffu:memory_mask;
    if(mode==M_VGA){
        previous=compatible || no_svga ? 0x3ffffu:memory_mask;
        // Tseng branch precedes MCGA in the native switch.
        if(!tseng && model==MCH_MCGA)return 0xffffu;
    }
    if((mode==M_VGA || mode==M_LIN8) && tseng &&
       (attr_mode&1) && (gfx_mode&0x40) && !(attr_mode&0x40))return memory_mask;
    if(mode==M_PC98)return 0xfffu;
    if(text){
        if(model==MCH_HERC && incolor)return 0x3fffu;
        if(model==MCH_HERC || model==MCH_MDA)return 0xfffu;
        if(egavga || model==MCH_MCGA)
            return compatible || no_svga ? memory_mask&0x3ffffu:memory_mask;
        return 0x3fffu;
    }
    if(mode==M_HERC_GFX && model==MCH_HERC && incolor)return 0x1ffffu;
    return previous;
}
struct VGA_FrameMasks {Bitu linear,planar;};
// Only the non-integrated frame branch applies the memory-mode clamp and
// recomputes planar units. Integrated frames deliberately retain planar history.
inline VGA_FrameMasks VGA_ResolveFrameMaskTail(Bitu linear,Bitu prior_planar,
    bool integrated,MachineType model,bool incolor_or_later,
    bool extended_memory,bool ignore_extended_memory){
    if(integrated)return {linear,prior_planar};
    const bool egavga=model==MCH_EGA || model==MCH_VGA;
    if(egavga && !extended_memory && !(ignore_extended_memory && model==MCH_VGA))
        linear&=0xffffu;
    const bool four_units=egavga || (model==MCH_HERC && incolor_or_later);
    return {linear,linear>>(four_units?2:1)};
}
#endif
