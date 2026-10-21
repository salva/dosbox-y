#ifndef DOSBOX_VGA_FONT_BINDINGS_H
#define DOSBOX_VGA_FONT_BINDINGS_H
#include <cstddef>
#include <cstdint>
#include <string>
// Logical font-bank selectors, resolved only against destination-owned storage.
// Address comparisons avoid undefined subtraction between unrelated allocations.
inline bool VGA_FontBindingsRecord(std::string &bytes,bool install,bool encode,
                                   uint8_t *(&tables)[2],uint8_t *storage,
                                   size_t storage_size,bool planar) {
    const size_t stride=planar ? 32768 : 8192;
    const size_t first=planar ? 2 : 0;
    // Planar glyph reads stride four bytes; last index is 8191*4.
    const size_t span=planar ? 8191*4+1 : 8192;
    if(!storage)return false;
    uint8_t indices[2]={0,0};
    if(encode) {
        for(unsigned i=0;i<2;++i){
            bool found=false;
            for(unsigned bank=0;bank<8;++bank){
                const size_t offset=first+bank*stride;
                if(offset<=storage_size && span<=storage_size-offset && tables[i]==storage+offset){
                    indices[i]=uint8_t(bank);found=true;break;
                }
            }
            if(!found)return false;
        }
    } else {
        if(bytes.size()!=7 || bytes.compare(0,4,"VF01")!=0 ||
           static_cast<unsigned char>(bytes[4])!=unsigned(planar))return false;
        for(unsigned i=0;i<2;++i)indices[i]=static_cast<unsigned char>(bytes[5+i]);
    }
    uint8_t *resolved[2]={nullptr,nullptr};
    for(unsigned i=0;i<2;++i){
        if(indices[i]>=8)return false;
        const size_t offset=first+size_t(indices[i])*stride;
        if(offset>storage_size || span>storage_size-offset)return false;
        resolved[i]=storage+offset;
    }
    if(encode){std::string out="VF01";out.push_back(char(planar));
        out.push_back(char(indices[0]));out.push_back(char(indices[1]));bytes.swap(out);}
    else if(install){tables[0]=resolved[0];tables[1]=resolved[1];}
    return true;
}
#endif
