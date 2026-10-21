#ifndef DOSBOX_RENDER_PALETTE_RECORD_H
#define DOSBOX_RENDER_PALETTE_RECORD_H
#include <cstdint>
#include <string>
#include <functional>
constexpr size_t RENDER_PaletteRecordSize=4+4+768+768+1+256+8+8;
// Pending and effective RGB are distinct across the palette-consumption
// boundary. Native LUT and gfx packing are reconstructed, never transported.
template<class Palette>
bool RENDER_PaletteRecord(std::string &bytes,bool install,bool encode,
    Palette &palette,uint32_t (&gfx)[256],unsigned mode,bool wide) {
    (void)wide; // Native LUT width is not payload.
    Palette staged=palette;uint32_t next_gfx[256]{};
    std::string out;size_t at=4;
    if(encode)out="RP02";
    else if(bytes.size()!=RENDER_PaletteRecordSize || bytes.compare(0,4,"RP02"))return false;
    auto integer=[&](uint64_t value,unsigned width)->uint64_t {
        if(encode){for(unsigned b=0;b<width;++b)out.push_back(char(value>>(8*b)));return value;}
        uint64_t result=0;for(unsigned b=0;b<width;++b)result|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*b);return result;
    };
    if(integer(mode,4)!=mode)return false;
    for(auto &rgb:staged.rgb){rgb.red=uint8_t(integer(rgb.red,1));rgb.green=uint8_t(integer(rgb.green,1));rgb.blue=uint8_t(integer(rgb.blue,1));}
    for(auto &rgb:staged.effective){rgb.red=uint8_t(integer(rgb.red,1));rgb.green=uint8_t(integer(rgb.green,1));rgb.blue=uint8_t(integer(rgb.blue,1));}
    bool valid=true;
    const auto changed=integer(staged.changed,1);if(changed>1)valid=false;staged.changed=changed!=0;
    for(auto &value:staged.modified){value=uint8_t(integer(value,1));if(value>1)valid=false;}
    const auto first=integer(staged.first,8),last=integer(staged.last,8);
    if(first>256 || last>255)valid=false;
    else{staged.first=decltype(staged.first)(first);staged.last=decltype(staged.last)(last);}
    for(unsigned i=0;i<256;++i){const auto &rgb=staged.rgb[i];
        next_gfx[i]=(uint32_t(rgb.red)<<16)|(uint32_t(rgb.green)<<8)|rgb.blue;}
    if(!valid)return false;
    if(encode){bytes.swap(out);return true;}
    if(install){palette=staged;for(unsigned i=0;i<256;++i)gfx[i]=next_gfx[i];}
    return true;
}
// Mode belongs to the saved renderer, not the fresh destination's old mode.
// Native color packing is reconstructed by the adapter after assignment.
template<class Palette,class Mode,class Rebuild>
bool RENDER_PreparePaletteRecord(const std::string &bytes,Palette &palette,
    Mode &mode,Rebuild rebuild,std::function<bool()> &prepared) {
    if(bytes.size()!=RENDER_PaletteRecordSize || bytes.compare(0,4,"RP02"))return false;
    unsigned saved_mode=0;for(unsigned b=0;b<4;++b)saved_mode|=unsigned(uint8_t(bytes[4+b]))<<(8*b);
    Palette next=palette;uint32_t scratch[256]{};auto copy=bytes;
    if(!RENDER_PaletteRecord(copy,true,false,next,scratch,saved_mode,false))return false;
    prepared=[&palette,&mode,next,saved_mode,rebuild](){
        if(unsigned(mode)!=saved_mode)return false;
        palette=next;rebuild();return true;
    };return true;
}
#endif
