#ifndef DOSBOX_RENDER_SOURCE_REBUILD_H
#define DOSBOX_RENDER_SOURCE_REBUILD_H
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <functional>
#include <memory>
#include <cstdlib>
// RS03 retains row-comparison history: it decides lazy-vs-scaler continuation,
// changed-line delivery, and future palette consumption. These are logical
// input pixels, not allocation padding, guard rows, pointers or native output.
// RS02's row-only representation could rebuild pixels but not this branch.
template<class State,class Allocate,class Release>
bool RENDER_SourceRebuild(std::string &bytes,bool install,bool encode,State &s,
    unsigned char *&buffer,unsigned &size,Allocate allocate,Release release) {
    const uint64_t width=s.src.width,height=s.src.height,bpp=s.src.bpp;
    const unsigned pixel_bytes=bpp==32?4:(bpp==15 || bpp==16?2:1);
    const uint64_t pitch=width*pixel_bytes,history=pitch*height;
    if(!width || !height || pitch>65536 || height>8192 || history>UINT32_MAX ||
       (bpp!=8 && bpp!=15 && bpp!=16 && bpp!=32))return false;
    constexpr uint64_t absent=UINT64_MAX;
    uint64_t row=absent;
    if(encode){
        if(!buffer || size<history || s.scale.cachePitch!=pitch)return false;
        if(s.scale.cacheRead){
            const uintptr_t p=reinterpret_cast<uintptr_t>(s.scale.cacheRead);
            const uintptr_t base=reinterpret_cast<uintptr_t>(buffer);
            if(p<base || p-base>history || (p-base)%pitch)return false;
            row=(p-base)/pitch;
        }
        std::string out="RS03";
        for(auto n:{width,height,bpp,row})for(unsigned b=0;b<8;++b)out.push_back(char(n>>(8*b)));
        out.push_back(char(s.scale.sourceCacheInvalid));
        out.append(reinterpret_cast<const char*>(buffer),size_t(history));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=37+history || bytes.compare(0,4,"RS03") || uint8_t(bytes[36])>1)return false;
    uint64_t fields[4]{};
    for(unsigned f=0;f<4;++f)for(unsigned b=0;b<8;++b)
        fields[f]|=uint64_t(uint8_t(bytes[4+f*8+b]))<<(8*b);
    if(fields[0]!=width || fields[1]!=height || fields[2]!=bpp ||
       (fields[3]!=absent && fields[3]>height))return false;
    if(!install)return true;
    const unsigned extent=unsigned(pitch*(height+16)+4096);
    auto *fresh=static_cast<unsigned char*>(allocate(extent));
    if(!fresh)return false;
    memset(fresh,0,extent);
    memcpy(fresh,bytes.data()+37,size_t(history));
    release(buffer);buffer=fresh;size=extent;
    s.scale.cachePitch=decltype(s.scale.cachePitch)(pitch);
    s.scale.cacheRead=fields[3]==absent?nullptr:buffer+size_t(fields[3]*pitch);
    s.scale.sourceCacheInvalid=bytes[36]!=0;
    return true;
}

// Own the replacement allocation until commit or abandoned preparation.
template<class State>
bool RENDER_PrepareSourceRebuild(const std::string &bytes,const State &mode,State &live,
    unsigned char *&buffer,unsigned &size,std::function<bool()> &prepared) {
    struct Storage {unsigned char *data=nullptr;~Storage(){free(data);}};
    auto owned=std::make_shared<Storage>();auto staged=mode;unsigned extent=0;auto copy=bytes;
    if(!RENDER_SourceRebuild(copy,true,false,staged,owned->data,extent,
        [](size_t n){return malloc(n);},[](void *p){free(p);}))return false;
    const auto pitch=staged.scale.cachePitch;
    const bool absent=staged.scale.cacheRead==nullptr,invalid=staged.scale.sourceCacheInvalid;
    const size_t offset=absent?0:size_t(staged.scale.cacheRead-owned->data);
    auto *binding=buffer;const auto capacity=size;
    const auto width=mode.src.width,height=mode.src.height,bpp=mode.src.bpp;
    prepared=[=,&live,&buffer,&size](){
        if(!owned->data || buffer!=binding || size!=capacity || live.src.width!=width ||
           live.src.height!=height || live.src.bpp!=bpp)return false;
        free(buffer);buffer=owned->data;owned->data=nullptr;size=extent;
        live.scale.cachePitch=pitch;live.scale.cacheRead=absent?nullptr:buffer+offset;
        live.scale.sourceCacheInvalid=invalid;return true;
    };return true;
}
#endif
