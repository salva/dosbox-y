#ifndef DOSBOX_VGA_SCANLINE_H
#define DOSBOX_VGA_SCANLINE_H
#include "vga_scanline_storage.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
// Native malloc-owned scanline scratch and retrace filter. Replacement allocation
// precedes mutation; configuration geometry still belongs to the full VGA owner.
inline bool VGA_ScanlineRecord(std::string &bytes,bool install,bool encode,
    uint8_t *&line,unsigned &size,float &retrace) {
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,
                  "scanline record requires binary32");
    auto valid=[](unsigned n){return !n || (n>=1024 && (n-1024)%4==0);};
    if(encode){
        if(!valid(size) || (size && !line) || !std::isfinite(retrace))return false;
        std::string out="VL01";
        uint32_t filter=0;std::memcpy(&filter,&retrace,4);
        for(uint32_t n : {uint32_t(size),filter})
            for(unsigned i=0;i<4;++i)out.push_back(char(n>>(8*i)));
        if(size)out.append(reinterpret_cast<const char*>(line),size);
        bytes.swap(out);return true;
    }
    if(bytes.size()<12 || bytes.compare(0,4,"VL01")!=0)return false;
    uint32_t values[2]={0,0};
    for(unsigned j=0;j<2;++j)for(unsigned i=0;i<4;++i)
        values[j]|=uint32_t(static_cast<unsigned char>(bytes[4+j*4+i]))<<(8*i);
    const unsigned next_size=values[0];float next_retrace=0;
    std::memcpy(&next_retrace,&values[1],4);
    if(!valid(next_size) || bytes.size()-12!=next_size || !std::isfinite(next_retrace))return false;
    if(!install)return true;
    std::unique_ptr<uint8_t,decltype(&std::free)> replacement(nullptr,&std::free);
    if(next_size && (size!=next_size || !line)){
        replacement.reset(static_cast<uint8_t*>(std::malloc(next_size)));
        if(!replacement)return false;
    }
    if(replacement || !next_size){std::free(line);line=replacement.release();}
    if(next_size)std::memcpy(line,bytes.data()+12,next_size);
    size=next_size;retrace=next_retrace;return true;
}
// VL02: scratch for a producer proven to overwrite all consumed bytes.
// Persist only logical source width and retrace filter; reconstruct allocation.
// Caller owns qualification of the producer and logical geometry binding.
inline bool VGA_RebuiltScanlineRecord(std::string &bytes,bool install,bool encode,
    uint8_t *&line,unsigned &size,float &retrace,unsigned source_width) {
    unsigned required=0;
    if (!source_width || source_width>65536 ||
        !VGA_ScanlineStorageSize(source_width,required)) return false;
    if (encode) {
        if (!std::isfinite(retrace) || !line || size<required) return false;
        uint32_t filter=0;std::memcpy(&filter,&retrace,4);
        std::string out="VL02";
        for (uint32_t value:{uint32_t(source_width),filter})
            for (unsigned b=0;b<4;++b) out.push_back(char(value>>(8*b)));
        bytes.swap(out);return true;
    }
    if (bytes.size()!=12 || bytes.compare(0,4,"VL02")) return false;
    uint32_t values[2]={};
    for(unsigned f=0;f<2;++f)for(unsigned b=0;b<4;++b)
        values[f]|=uint32_t(uint8_t(bytes[4+f*4+b]))<<(8*b);
    float next=0;std::memcpy(&next,&values[1],4);
    if(values[0]!=source_width || !std::isfinite(next)) return false;
    if(!install)return true;
    // Always stage: callers may have an unrelated destination allocation.
    auto *replacement=static_cast<uint8_t*>(std::malloc(required));
    if(!replacement)return false;
    std::memset(replacement,0,required);
    std::free(line);line=replacement;size=required;retrace=next;return true;
}
#endif
