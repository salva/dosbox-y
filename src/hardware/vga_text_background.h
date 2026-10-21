#ifndef DOSBOX_VGA_TEXT_BACKGROUND_H
#define DOSBOX_VGA_TEXT_BACKGROUND_H
#include <cstdint>
// Derived lookup only. Do not replay VGA_SetBlinking: that setter also changes
// guest attribute/Tandy registers, which are independently owned logical state.
inline void VGA_RebuildTextBackground(uint32_t *table,bool blinking){
    for(unsigned i=0;i<16;++i){
        const uint32_t color=(blinking && i>=8)?i-8:i;
        table[i]=color|(color<<8)|(color<<16)|(color<<24);
    }
}
#endif
