#ifndef DOSBOX_VGA_FONT_STORAGE_H
#define DOSBOX_VGA_FONT_STORAGE_H
#include "vga_font_bindings.h"
#include <cstring>
#include <limits>
// Backing stores plus bindings; planar mode fonts live solely in VRAM.
// The inactive host font array is not payload in planar mode. Sizes match the
// destination configuration; no allocation addresses enter the record.
inline bool VGA_FontStorageRecord(std::string &bytes,bool install,bool encode,
    uint8_t *(&tables)[2],uint8_t *memory,size_t memory_size,
    uint8_t *font,size_t font_size,bool planar) {
    if(!memory || !font || memory_size>std::numeric_limits<size_t>::max()-27 ||
       font_size>std::numeric_limits<size_t>::max()-27-memory_size)return false;
    const size_t saved_font_size=planar?0:font_size;
    const size_t expected=27+memory_size+saved_font_size;
    std::string bindings;
    if(encode) {
        if(!VGA_FontBindingsRecord(bindings,false,true,tables,
            planar?memory:font,planar?memory_size:font_size,planar))return false;
        std::string out="VS02";
        for(size_t size : {memory_size,saved_font_size})
            for(unsigned i=0;i<8;++i)out.push_back(char(uint64_t(size)>>(8*i)));
        out+=bindings;
        out.append(reinterpret_cast<const char*>(memory),memory_size);
        if(!planar)out.append(reinterpret_cast<const char*>(font),font_size);
        bytes.swap(out);return true;
    }
    if(bytes.size()!=expected || bytes.compare(0,4,"VS02")!=0)return false;
    size_t at=4;
    for(size_t size : {memory_size,saved_font_size}) {
        uint64_t captured=0;
        for(unsigned i=0;i<8;++i)captured|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);
        if(captured!=size)return false;
    }
    bindings=bytes.substr(20,7);
    // Resolve into local slots before committing contents or live bindings.
    uint8_t *resolved[2]={tables[0],tables[1]};
    if(!VGA_FontBindingsRecord(bindings,true,false,resolved,
        planar?memory:font,planar?memory_size:font_size,planar))return false;
    if(install) {
        std::memcpy(memory,bytes.data()+27,memory_size);
        if(!planar)std::memcpy(font,bytes.data()+27+memory_size,font_size);
        tables[0]=resolved[0];tables[1]=resolved[1];
    }
    return true;
}
#endif
