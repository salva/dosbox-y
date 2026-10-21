#ifndef DOSBOX_VGA_EFFECTIVE_GEOMETRY_H
#define DOSBOX_VGA_EFFECTIVE_GEOMETRY_H
#include "vga_output_geometry.h"
// Applied output geometry. Counts are resolved setup inputs at the conditional
// geometry commit, not current CRTC or derived screen_ratio cache bits.
struct VGA_EffectiveGeometry {
    bool valid=false;
    VGA_OutputRatioInputs ratio;
    Bitu width=0,height=0,depth=0;
    Bitu hdend=0,htotal=0,hrstart=0,hrend=0;
    Bitu vdend=0,vtotal=0,vrstart=0,vrend=0;
    // Latest completed setup scan extent; commits independently of output resize.
    Bitu setup_height=0;
};
inline VGA_OutputRatios VGA_ReconstructEffectiveGeometry(const VGA_EffectiveGeometry &s) {
    return VGA_ReconstructOutputRatios(s.ratio,s.width,s.height,s.hdend,s.htotal,
        s.hrstart,s.hrend,s.vdend,s.vtotal,s.vrstart,s.vrend);
}
// Used at the existing setup assignment boundary only. This does not start or
// end acquisition, change raster/event state, or perform renderer setup.
template<class Draw>
void VGA_CommitEffectiveGeometry(VGA_EffectiveGeometry &effective,Draw &draw,
    const VGA_EffectiveGeometry &next,double calculated_ratio) {
    draw.width=next.width;draw.height=next.height;
    draw.screen_ratio=calculated_ratio;draw.bpp=next.depth;
    const auto extent=effective.setup_height;
    effective=next;effective.setup_height=extent;
}
#endif
