#ifndef DOSBOX_VGA_FONT_RECONSTRUCTION_H
#define DOSBOX_VGA_FONT_RECONSTRUCTION_H
#include <cstddef>
#include <cstdint>
// Derived pointers only. No hardware writes, payload or guest advancement.
inline bool VGA_ReconstructPlanarFonts(uint8_t *(&tables)[2],uint8_t *memory,
    size_t size,uint32_t mask,uint8_t selector,bool vga) {
    if(!memory)return false;
    unsigned banks[2]={unsigned(selector&3)<<1,unsigned(selector&12)>>1};
    if(vga){banks[0]|=(selector&16)>>4;banks[1]|=(selector&32)>>5;}
    size_t offsets[2];
    for(unsigned i=0;i<2;++i){
        offsets[i]=size_t((banks[i]*8192u)&mask)*4u+2;
        if(offsets[i]>size || 8191u*4u+1u>size-offsets[i])return false;
    }
    for(unsigned i=0;i<2;++i)tables[i]=memory+offsets[i];
    return true;
}
struct VGA_PlanarFontInputs { uint32_t mask; uint8_t selector; bool vga; uint32_t source_width=0; };
#endif
