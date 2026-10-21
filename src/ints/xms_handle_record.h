#ifndef DOSBOX_XMS_HANDLE_RECORD_H
#define DOSBOX_XMS_HANDLE_RECORD_H
#include <string>
#include <vector>
#include <cstdint>
#include <limits>
// XH01: count + fixed14 bytes/slot (free,size64,physical head32,locks8).
// Free-slot history is retained, never treated as an owned allocation. No host
// pointers or allocator storage. Memory's staged graph owns saved chain admission.
template<class Block,class Allocation>
bool XMS_HandleRecord(std::string &bytes,bool install,bool encode,Block *live,
                      unsigned count,Allocation allocation) {
    if(!live || count<4 || count>256)return false;
    auto word=[](std::string &out,uint64_t value,unsigned size){
        for(unsigned i=0;i<size;++i)out.push_back(char(value>>(8*i)));
    };
    if(encode){
        std::string out="XH01";word(out,count,4);
        for(unsigned i=0;i<count;++i){
            out.push_back(live[i].free?1:0);word(out,uint64_t(live[i].size),8);
            word(out,uint32_t(live[i].mem),4);out.push_back(char(live[i].locked));
        }
        if(!XMS_HandleRecord(out,false,false,live,count,allocation))return false;
        bytes.swap(out);return true;
    }
    if(bytes.size()!=8+size_t(count)*14 || bytes.compare(0,4,"XH01"))return false;
    auto number=[&](size_t at,unsigned size){uint64_t v=0;
        for(unsigned i=0;i<size;++i)v|=uint64_t(uint8_t(bytes[at+i]))<<(8*i);return v;};
    if(number(4,4)!=count)return false;
    std::vector<Block> saved(count);
    for(unsigned i=0;i<count;++i){
        const size_t at=8+size_t(i)*14;
        if(uint8_t(bytes[at])>1)return false;
        const auto size=number(at+1,8);const uint32_t raw=uint32_t(number(at+9,4));
        if(size>std::numeric_limits<decltype(saved[i].size)>::max())return false;
        saved[i].free=bytes[at]!=0;saved[i].size=decltype(saved[i].size)(size);
        // Defined two's-complement wire conversion, no out-of-range unsigned cast.
        saved[i].mem=raw<=INT32_MAX?int32_t(raw):-1-int32_t(UINT32_MAX-raw);
        saved[i].locked=uint8_t(bytes[at+13]);
        if(!i) {if(saved[i].free || size || saved[i].mem!=-1 || saved[i].locked)return false;continue;}
        if(saved[i].free)continue;
        if(!allocation(saved[i].mem,size))return false;
        if(!size)continue;
        const uint64_t end=uint64_t(saved[i].mem)+(size/4+(size%4!=0));
        for(unsigned j=1;j<i;++j)if(!saved[j].free && saved[j].size){
            const uint64_t other_end=uint64_t(saved[j].mem)+
                (uint64_t(saved[j].size)/4+(saved[j].size%4!=0));
            if(uint64_t(saved[i].mem)<other_end && uint64_t(saved[j].mem)<end)return false;
        }
    }
    if(install)for(unsigned i=0;i<count;++i)live[i]=saved[i];
    return true;
}
#endif
