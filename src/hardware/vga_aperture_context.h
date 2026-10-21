#ifndef DOSBOX_VGA_APERTURE_CONTEXT_H
#define DOSBOX_VGA_APERTURE_CONTEXT_H
extern bool vga_aperture_fill_ram;
// Resolved BIOS/configuration context for CPU aperture reconstruction, not a
// serialized cache. The restore owner must supply validated source semantics;
// ordinary setup resolves these from live BIOS/configuration/ETen policy.
struct VGA_ApertureContext {
    bool extended_mode;
    unsigned window_size;
    bool window_literal;
    bool fill_ram;
};
// Validate only the selected native window branch. Preserve existing unsigned
// arithmetic and branch irrelevance; reject zero-page plans before publication.
inline bool VGA_ValidApertureContext(const VGA_ApertureContext &context,
                                     bool force_a000,unsigned miscellaneous) {
    if(force_a000 || ((miscellaneous>>2)&3)!=0 || !context.extended_mode ||
       (context.window_size>=0x10000 && !context.window_literal))return true;
    return ((context.window_size+0xfffu)>>12u)!=0;
}
#endif
