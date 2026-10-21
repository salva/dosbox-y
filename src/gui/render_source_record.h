#ifndef DOSBOX_RENDER_SOURCE_RECORD_H
#define DOSBOX_RENDER_SOURCE_RECORD_H
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
// Existing destination allocation only; this is source-cache ownership, not
// full scaler/frame/write caches or host output buffers.
template<class Size>
bool RENDER_SourceRecord(std::string &bytes,bool install,bool encode,
    unsigned char *buffer,unsigned size,unsigned char *&cursor,Size &pitch) {
    constexpr uint64_t null=UINT64_MAX;
    uint64_t offset=null,next_pitch=pitch;
    if(encode){
        if(cursor){
            const auto ptr=reinterpret_cast<uintptr_t>(cursor),base=reinterpret_cast<uintptr_t>(buffer);
            if(!buffer || ptr<base || ptr-base>size)return false;
            offset=ptr-base;
        }
        if((size && !buffer) || next_pitch>size)return false;
        std::string out="RS01";
        for(auto value:{uint64_t(size),offset,next_pitch})for(unsigned b=0;b<8;++b)out.push_back(char(value>>(8*b)));
        if(size)out.append(reinterpret_cast<const char*>(buffer),size);
        bytes.swap(out);return true;
    }
    if(bytes.size()<28 || bytes.compare(0,4,"RS01"))return false;
    uint64_t fields[3]{};
    for(unsigned f=0;f<3;++f)for(unsigned b=0;b<8;++b)fields[f]|=uint64_t(static_cast<unsigned char>(bytes[4+f*8+b]))<<(8*b);
    if(fields[0]!=size || bytes.size()-28!=size || (size && !buffer) ||
       (fields[1]!=null && (!buffer || fields[1]>size)) || fields[2]>size ||
       fields[2]>std::numeric_limits<Size>::max())return false;
    if(install){
        if(size)memcpy(buffer,bytes.data()+28,size);
        cursor=fields[1]==null?nullptr:buffer+size_t(fields[1]);pitch=Size(fields[2]);
    }
    return true;
}
#endif
