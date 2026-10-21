#ifndef DOSBOX_SURFACE_BUFFER_RECORD_H
#define DOSBOX_SURFACE_BUFFER_RECORD_H
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
// Borrowed, already-acquired direct surface capability. Rows exclude padding;
// identity/geometry/format are local prerequisites, never transported pointers.
struct SurfaceBufferView {
    uint8_t *base;
    uint32_t width,height,pitch,bytes_per_pixel;
    uint32_t red,green,blue,alpha;
};
template<class Pitch>
bool SurfaceBufferRecord(std::string &bytes,bool install,bool encode,
    const SurfaceBufferView &view,uint8_t *&cursor,Pitch &pitch,size_t record_offset=0) {
    const uint64_t row=uint64_t(view.width)*view.bytes_per_pixel;
    const uint64_t span=uint64_t(view.pitch)*(view.height?view.height-1:0)+row;
    if(record_offset>bytes.size() || (encode && record_offset))return false;
    if(!view.base || !view.width || !view.height || !view.bytes_per_pixel ||
       view.bytes_per_pixel>4 || row>view.pitch || span>SIZE_MAX ||
       row*view.height>SIZE_MAX-44)return false;
    const uint32_t guards[8]={view.width,view.height,view.pitch,view.bytes_per_pixel,
        view.red,view.green,view.blue,view.alpha};
    uint64_t offset=0;
    if(encode){
        const auto ptr=reinterpret_cast<uintptr_t>(cursor),base=reinterpret_cast<uintptr_t>(view.base);
        if(!cursor || ptr<base || ptr-base>span || pitch!=view.pitch)return false;
        offset=ptr-base;
        std::string out="SB01";
        for(auto value:guards)for(unsigned b=0;b<4;++b)out.push_back(char(value>>(8*b)));
        for(unsigned b=0;b<8;++b)out.push_back(char(offset>>(8*b)));
        for(uint32_t y=0;y<view.height;++y)out.append(reinterpret_cast<const char*>(view.base)+size_t(y)*view.pitch,size_t(row));
        bytes.swap(out);return true;
    }
    if(bytes.size()-record_offset<44 || bytes.compare(record_offset,4,"SB01") || bytes.size()-record_offset-44!=row*view.height ||
       view.pitch>std::numeric_limits<Pitch>::max())return false;
    for(unsigned f=0;f<8;++f){
        uint32_t value=0;for(unsigned b=0;b<4;++b)value|=uint32_t(static_cast<unsigned char>(bytes[record_offset+4+4*f+b]))<<(8*b);
        if(value!=guards[f])return false;
    }
    for(unsigned b=0;b<8;++b)offset|=uint64_t(static_cast<unsigned char>(bytes[record_offset+36+b]))<<(8*b);
    if(offset>span)return false;
    if(install){
        for(uint32_t y=0;y<view.height;++y)memcpy(view.base+size_t(y)*view.pitch,bytes.data()+record_offset+44+size_t(y)*size_t(row),size_t(row));
        cursor=view.base+size_t(offset);pitch=Pitch(view.pitch);
    }
    return true;
}
#endif
