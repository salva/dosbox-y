#ifndef DOSBOX_VGA_MEMORY_GEOMETRY_H
#define DOSBOX_VGA_MEMORY_GEOMETRY_H
#include <cstdint>
// Derived draw addressing; mirrors native SetupDrawing wrap policy. No payload,
// register/setup replay, event delivery, or host acquisition.
inline uint32_t VGA_DrawLinearMask(uint32_t memory_mask,bool integrated_svga,
    bool vga,bool ega,bool compatible_chain4,bool no_svga) {
    if(!integrated_svga && (ega || (vga && (compatible_chain4 || no_svga))))
        memory_mask&=0x3ffffu;
    return memory_mask;
}
#endif
