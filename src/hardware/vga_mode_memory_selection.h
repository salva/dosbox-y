#ifndef DOSBOX_VGA_MODE_MEMORY_SELECTION_H
#define DOSBOX_VGA_MODE_MEMORY_SELECTION_H
#include "vga.h"
#include "vga_memory_selection.h"
// Resolve the complete ordinary EGA/VGA current-mode branch without touching
// banks, mappings, registers, events or applied raster configuration. Unknown
// modes preserve the caller's result. Machine-specific routes remain separate.
inline bool VGA_ResolveModeMemoryHandler(VGAModes mode,bool chained,bool compatible,
    bool complex,bool optimize,bool tseng,bool delay,bool integrated,
    VGA_MemorySelection &result) {
    VGA_MemorySelection next;
    switch(mode) {
    case M_LIN15: case M_LIN16: case M_LIN24: case M_LIN32:
    case M_PACKED4: case M_AMSTRAD:
        next=delay?VGA_MemorySelection::MapSlow:VGA_MemorySelection::Map;
        break;
    case M_TEXT: case M_CGA2: case M_CGA4: case M_DCGA:
    case M_LIN8: case M_LIN4: case M_VGA: case M_EGA:
        next=VGA_SelectMemoryHandler(chained,compatible,complex,optimize,tseng,
            mode==M_VGA,mode==M_EGA,delay);
        break;
    default:return false;
    }
    if(integrated && mode!=M_EGA && mode!=M_LIN4)
        next=delay?VGA_MemorySelection::MapSlow:VGA_MemorySelection::Map;
    result=next;return true;
}
#endif
