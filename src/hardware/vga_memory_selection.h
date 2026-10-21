#ifndef DOSBOX_VGA_MEMORY_SELECTION_H
#define DOSBOX_VGA_MEMORY_SELECTION_H
// Selection only for the existing CGA/LIN4/LIN8/EGA/VGA branch. Mapping,
// aperture, banks, TLB and machine-specific routes remain native owner work.
enum class VGA_MemorySelection { Map, MapSlow, Chained, ChainedSlow, TsengSlow, PlanarFast, Planar };
inline VGA_MemorySelection VGA_SelectMemoryHandler(bool chained,bool compatible,
    bool complex,bool optimize,bool tseng,bool vga_mode,bool ega_mode,bool delay) {
    if(chained){
        if(compatible){
            if(!complex && optimize)
                return tseng ? (delay ? VGA_MemorySelection::MapSlow : VGA_MemorySelection::Map) : VGA_MemorySelection::Chained;
            return tseng ? VGA_MemorySelection::TsengSlow : VGA_MemorySelection::ChainedSlow;
        }
        if((complex || !optimize) && tseng && vga_mode)return VGA_MemorySelection::TsengSlow;
        return delay ? VGA_MemorySelection::MapSlow : VGA_MemorySelection::Map;
    }
    return !complex && optimize && (ega_mode || vga_mode) ? VGA_MemorySelection::PlanarFast : VGA_MemorySelection::Planar;
}
#endif
