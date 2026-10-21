#ifndef DOSBOX_VGA_PAGE_RECORD_H
#define DOSBOX_VGA_PAGE_RECORD_H
#include <cstdint>
#include <string>
// Logical installed VGA aperture, not a replay of configuration writers.
// IDs are resolved by the native owner; no native pointer crosses this record.
constexpr size_t VGA_PageRecordSize=4+8+8+1+32;
inline bool VGA_PageBaseValid(uint64_t base) {
    // VGA_SetupHandlers emits A0000, B0000 or B8000 only. Merely bounding
    // the value admits unsupported address-subtraction origins in handlers.
    return base==0xa0 || base==0xb0 || base==0xb8;
}
template<class Get,class Set,class Flush>
bool VGA_PageRecord(std::string &bytes,bool install,bool encode,
    Bitu &base,Bitu &mask,bool &odd_even,Get get,Set set,Flush flush) {
    uint64_t next_base=base,next_mask=mask;
    bool next_odd=odd_even;
    uint8_t ids[32]{};
    if(encode){
        if(!VGA_PageBaseValid(next_base) || next_mask>0x1ffff)return false;
        for(unsigned i=0;i<32;++i){ids[i]=get(i);if(!ids[i] || ids[i]>8)return false;}
        std::string out="VP01";
        for(auto value:{next_base,next_mask})for(unsigned i=0;i<8;++i)out.push_back(char(value>>(8*i)));
        out.push_back(char(next_odd));
        for(auto id:ids)out.push_back(char(id));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=VGA_PageRecordSize || bytes.compare(0,4,"VP01"))return false;
    next_base=next_mask=0;
    for(unsigned i=0;i<8;++i){
        next_base|=uint64_t(static_cast<unsigned char>(bytes[4+i]))<<(8*i);
        next_mask|=uint64_t(static_cast<unsigned char>(bytes[12+i]))<<(8*i);
    }
    // This owner represents only the 128KB EGA/VGA aperture.
    if(!VGA_PageBaseValid(next_base) || next_mask>0x1ffff)return false;
    if(static_cast<unsigned char>(bytes[20])>1)return false;
    next_odd=bytes[20]!=0;
    for(unsigned i=0;i<32;++i){ids[i]=static_cast<uint8_t>(bytes[21+i]);if(!ids[i] || ids[i]>8)return false;}
    if(install){
        base=Bitu(next_base);mask=Bitu(next_mask);odd_even=next_odd;
        for(unsigned i=0;i<32;++i)set(i,ids[i]);
        flush();
    }
    return true;
}
#endif
