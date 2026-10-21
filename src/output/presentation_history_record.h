#ifndef DOSBOX_PRESENTATION_HISTORY_RECORD_H
#define DOSBOX_PRESENTATION_HISTORY_RECORD_H
#include <cstdint>
#include <string>
#include <cstring>
// PH03: width,height,current-frame completed pixels (u32 LE), then RGB8 canvas.
// Canvas is the composed observable image: current emitted prefix plus retained
// previous-frame pixels. Unchanged scaler rows advance without stores, so the
// suffix is required continuation history too, not an unproduced scratch buffer.
// No stride, mask, native cursor, padding or allocation is payload.
// This adapter supports lossless RGB888 packed storage; other local formats refuse.
template<class View,class Pitch>
bool PresentationHistoryRecord(std::string &bytes,bool install,bool encode,
    const View &v,uint8_t *&cursor,Pitch &pitch,size_t start=0){
    const uint64_t row=uint64_t(v.width)*v.bytes_per_pixel;
    if(!v.base || !v.width || !v.height || v.bytes_per_pixel<3 || v.bytes_per_pixel>4 ||
       row>v.pitch || uint64_t(v.pitch)*v.height>SIZE_MAX || v.pitch>uint64_t(Pitch(-1)) ||
       uint64_t(v.width)*v.height>UINT32_MAX ||
       uint64_t(v.width)*v.height>(SIZE_MAX-16)/3 ||
       start>bytes.size() || (encode && start))return false;
    unsigned shifts[3];const uint32_t masks[3]={v.red,v.green,v.blue};
    for(unsigned c=0;c<3;++c){unsigned n=0;while(n<32 && masks[c]!=(uint32_t(255)<<n))++n;
        if(n>24 || n+8>v.bytes_per_pixel*8)return false;shifts[c]=n;}
    if((v.red&v.green)||(v.red&v.blue)||(v.green&v.blue))return false;
    auto get=[&](size_t at){uint32_t n=0;for(unsigned b=0;b<4;++b)n|=uint32_t(uint8_t(bytes[at+b]))<<(b*8);return n;};
    uint32_t pixels=0;
    if(encode){
        const uintptr_t p=reinterpret_cast<uintptr_t>(cursor),base=reinterpret_cast<uintptr_t>(v.base);
        if(!cursor || p<base || pitch!=v.pitch)return false;
        const uint64_t y=(p-base)/v.pitch, xbytes=(p-base)%v.pitch;
        if(y>v.height || xbytes>row || xbytes%v.bytes_per_pixel ||
           (y==v.height && xbytes) || uint64_t(v.width)*v.height>UINT32_MAX)return false;
        pixels=uint32_t(y*v.width+xbytes/v.bytes_per_pixel);
        if(uint64_t(v.height)*v.width*3>SIZE_MAX-16)return false;
        std::string out="PH03";
        for(auto n:{v.width,v.height,pixels})for(unsigned b=0;b<4;++b)out.push_back(char(n>>(b*8)));
        for(uint32_t y=0;y<v.height;++y)for(uint32_t x=0;x<v.width;++x){
            uint32_t pixel=0;memcpy(&pixel,v.base+size_t(y)*v.pitch+size_t(x)*v.bytes_per_pixel,v.bytes_per_pixel);
            for(auto shift:shifts)out.push_back(char(pixel>>shift));
        }
        bytes.swap(out);return true;
    }
    if(bytes.size()-start<16 || bytes.compare(start,4,"PH03") || get(start+4)!=v.width || get(start+8)!=v.height)return false;
    pixels=get(start+12);
    if(uint64_t(pixels)>uint64_t(v.width)*v.height || uint64_t(v.height)*v.width*3!=bytes.size()-start-16)return false;
    if(install){
        size_t at=start+16;
        for(uint32_t y=0;y<v.height;++y)for(uint32_t x=0;x<v.width;++x){
            uint32_t pixel=0;auto *dst=v.base+size_t(y)*v.pitch+size_t(x)*v.bytes_per_pixel;
            memcpy(&pixel,dst,v.bytes_per_pixel);pixel&=~(v.red|v.green|v.blue);
            for(auto shift:shifts)pixel|=uint32_t(uint8_t(bytes[at++]))<<shift;
            memcpy(dst,&pixel,v.bytes_per_pixel);
        }
        cursor=v.base+size_t(pixels/v.width)*v.pitch+size_t(pixels%v.width)*v.bytes_per_pixel;pitch=Pitch(v.pitch);
    }
    return true;
}
#endif
