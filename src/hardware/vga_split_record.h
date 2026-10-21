#ifndef DOSBOX_VGA_SPLIT_RECORD_H
#define DOSBOX_VGA_SPLIT_RECORD_H
#include "vga_split_compare.h"
#include <string>
#include <limits>
static constexpr size_t VGA_SplitRecordSize=32;
// SP01 keeps the applied latch recipe independently of newly written registers.
// No draw cache bits or host state. Unsigned blank subtraction stays native.
template<class Draw>
bool VGA_SplitRecord(std::string &bytes,bool install,bool encode,
                     VGA_SplitCompareInputs &effective,Draw &draw) {
    auto next=effective;
    uint64_t values[3]={next.compare,next.render_max,next.blank_skip};
    unsigned source=next.source,s3=next.s3,interlaced=next.interlaced;
    if(!encode){
        if(bytes.size()!=VGA_SplitRecordSize || bytes.compare(0,4,"SP01") || bytes[7]!=0)return false;
        source=uint8_t(bytes[4]);s3=uint8_t(bytes[5]);interlaced=uint8_t(bytes[6]);
        for(unsigned i=0;i<3;++i){values[i]=0;for(unsigned b=0;b<8;++b)
            values[i]|=uint64_t(uint8_t(bytes[8+8*i+b]))<<(8*b);}
    }
    if(source>2 || s3>1 || interlaced>1)return false;
    for(auto v:values)if(v>UINT32_MAX || v>uint64_t(std::numeric_limits<Bitu>::max()))return false;
    if(source<2 && (s3 || interlaced || values[0] || values[1] || values[2]))return false;
    if(source==2 && (!values[1] || values[0]==UINT32_MAX))return false;
    next={uint8_t(source),bool(s3),bool(interlaced),Bitu(values[0]),Bitu(values[1]),Bitu(values[2])};
    const Bitu resolved=VGA_ReconstructSplitCompare(next);
    if(encode){
        if(draw.split_line!=resolved)return false;
        std::string out="SP01";out.push_back(char(source));out.push_back(char(s3));
        out.push_back(char(interlaced));out.push_back(0);
        for(auto v:values)for(unsigned b=0;b<8;++b)out.push_back(char(v>>(8*b)));
        bytes.swap(out);
    }else if(install)VGA_ApplySplitCompare(effective,draw,next);
    return true;
}
#endif
