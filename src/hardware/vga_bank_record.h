#ifndef DOSBOX_VGA_BANK_RECORD_H
#define DOSBOX_VGA_BANK_RECORD_H
#include "vga_bank_reconstruction.h"
#include <cstdint>
#include <limits>
#include <string>
// Logical bank registers/granularity, not cached full offsets or page topology.
static constexpr size_t VGA_BankRecordSize=22;
template<class Banks,class Device>
bool VGA_BankRecord(std::string &bytes,bool install,bool encode,Banks &banks,
                    Device &device,bool integrated) {
    auto next=banks;auto next_device=device;
    uint64_t granularity=banks.bank_size;
    uint32_t read=integrated?device.rbank_offset:0,write=integrated?device.wbank_offset:0;
    if(!encode){
        if(bytes.size()!=VGA_BankRecordSize || bytes.compare(0,4,"BK01"))return false;
        next.bank_read=uint8_t(bytes[4]);next.bank_write=uint8_t(bytes[5]);
        granularity=0;read=0;write=0;
        for(unsigned b=0;b<8;++b)granularity|=uint64_t(uint8_t(bytes[6+b]))<<(8*b);
        for(unsigned b=0;b<4;++b){read|=uint32_t(uint8_t(bytes[14+b]))<<(8*b);write|=uint32_t(uint8_t(bytes[18+b]))<<(8*b);}
    }
    if(granularity>uint64_t(std::numeric_limits<decltype(next.bank_size)>::max()) ||
       (!integrated && (read || write)))return false;
    next.bank_size=decltype(next.bank_size)(granularity);
    if(integrated){next_device.rbank_offset=read;next_device.wbank_offset=write;}
    VGA_RebuildBankOffsets(next,next_device,integrated);
    if(encode){
        std::string out="BK01";out.push_back(char(next.bank_read));out.push_back(char(next.bank_write));
        for(unsigned b=0;b<8;++b)out.push_back(char(granularity>>(8*b)));
        for(auto n:{read,write})for(unsigned b=0;b<4;++b)out.push_back(char(n>>(8*b)));
        bytes.swap(out);
    }else if(install){banks=next;if(integrated)device=next_device;}
    return true;
}
#endif
