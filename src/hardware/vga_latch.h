#ifndef DOSBOX_VGA_LATCH_H
#define DOSBOX_VGA_LATCH_H
#include <cstdint>
#include <string>
// Planar read latches are guest-visible through subsequent mode-1 writes.
// Logical value only: no union layout or native address in the record.
inline bool VGA_LatchRecord(std::string &bytes,bool install,bool encode,uint32_t &latch) {
    if(encode){
        std::string out="VG01";
        for(unsigned i=0;i<4;++i)out.push_back(char(latch>>(8*i)));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=8 || bytes.compare(0,4,"VG01")!=0)return false;
    uint32_t next=0;
    for(unsigned i=0;i<4;++i)next|=uint32_t(static_cast<unsigned char>(bytes[4+i]))<<(8*i);
    if(install)latch=next;
    return true;
}
#endif
