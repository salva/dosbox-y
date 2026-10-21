#ifndef DOSBOX_RENDER_PALETTE_REBUILD_H
#define DOSBOX_RENDER_PALETTE_REBUILD_H
#include <cstdint>
// Effective RGB is the palette consumed by the current raster. rgb[] can
// already contain pending writes for the next Check_Palette boundary.
template<class Palette,class Map>
void RENDER_RebuildPalette(Palette &p,unsigned mode,unsigned wide_mode,Map map) {
    for(unsigned i=0;i<256;++i) {
        const auto &c=p.effective[i];
        const auto native=map(c.red,c.green,c.blue);
        if(mode==wide_mode)p.lut.b32[i]=uint32_t(native);
        else p.lut.b16[i]=uint16_t(native);
    }
}
// Simple truecolor scalers first produce canonical RGB32. Adapt only when
// the destination channel packing differs; this callback is never payload.
template<class Scale,class Map>
void RENDER_RebuildOutputMapping(Scale &s,unsigned wide_mode,Map map) {
    s.mapRGB32=nullptr;
    if(unsigned(s.outMode)==wide_mode &&
       ((uint32_t(map(255,0,0))&0xffffff)!=0xff0000 ||
        (uint32_t(map(0,255,0))&0xffffff)!=0x00ff00 ||
        (uint32_t(map(0,0,255))&0xffffff)!=0x0000ff))s.mapRGB32=map;
}
// This lookup follows pending writes (RENDER_SetPal), unlike the raster LUT.
template<class Palette>
void RENDER_RebuildPendingPalette(const Palette &p,uint32_t (&gfx)[256],unsigned blue_shift) {
    for(unsigned i=0;i<256;++i){const auto &c=p.rgb[i];
        gfx[i]=blue_shift==0 ? (uint32_t(c.red)<<16)|(uint32_t(c.green)<<8)|c.blue :
                              (uint32_t(c.blue)<<16)|(uint32_t(c.green)<<8)|c.red;
    }
}
#endif
