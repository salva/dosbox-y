#ifndef DOSBOX_RENDER_LINES_RECORD_H
#define DOSBOX_RENDER_LINES_RECORD_H
#include <cstdint>
#include <string>
// Native allocations are destination-owned. Exact extents are prerequisites,
// not inferred from the current mode or source height.
template<class Index>
bool RENDER_LinesRecord(std::string &bytes,bool install,bool encode,
    uint8_t *aspect,unsigned aspect_count,uint16_t *changed,unsigned changed_count,Index &index) {
    if((aspect_count && !aspect) || (changed_count && !changed))return false;
    std::string out;size_t at=4;
    if(encode)out="RL01";
    else if(bytes.size()<20 || bytes.compare(0,4,"RL01"))return false;
    auto integer=[&](uint64_t value,unsigned width)->uint64_t {
        if(encode){for(unsigned b=0;b<width;++b)out.push_back(char(value>>(8*b)));return value;}
        uint64_t result=0;for(unsigned b=0;b<width;++b)result|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*b);return result;
    };
    if(integer(aspect_count,4)!=aspect_count || integer(changed_count,4)!=changed_count)return false;
    if(!encode && (bytes.size()-20!=uint64_t(aspect_count)+uint64_t(changed_count)*2))return false;
    const auto next_index=integer(index,8);
    if((changed_count && next_index>=changed_count) || (!changed_count && next_index))return false;
    // Preflight has no allocation-dependent stores; values are native uint8/16.
    if(encode){
        for(unsigned i=0;i<aspect_count;++i)integer(aspect[i],1);
        for(unsigned i=0;i<changed_count;++i)integer(changed[i],2);
        bytes.swap(out);return true;
    }
    if(install){
        for(unsigned i=0;i<aspect_count;++i)aspect[i]=uint8_t(integer(0,1));
        for(unsigned i=0;i<changed_count;++i)changed[i]=uint16_t(integer(0,2));
        index=Index(next_index);
    }
    return true;
}
#endif
