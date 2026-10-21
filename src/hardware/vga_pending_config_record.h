#ifndef DOSBOX_VGA_PENDING_CONFIG_RECORD_H
#define DOSBOX_VGA_PENDING_CONFIG_RECORD_H
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
// Effective logical configuration, distinct from raw registers and applied
// raster. Partial register writes preserve upper bits; BIOS/integrated paths
// assign these independently. real_start is the display-start event latch.
// Memory masks/dispatch and address-shift caches are reconstructed elsewhere.
static constexpr size_t VGA_PendingConfigRecordSize=4+9*8;
template<class Config>
bool VGA_PendingConfigRecord(std::string &bytes,bool install,bool encode,Config &config) {
    auto next=config;size_t at=4;
    if(!encode && (bytes.size()!=VGA_PendingConfigRecordSize || bytes.compare(0,4,"PC01")))return false;
    bool ok=true;std::string out="PC01";
    auto field=[&](auto &v){
        using T=typename std::remove_reference<decltype(v)>::type;
        uint64_t raw=uint64_t(v);
        if(encode){for(unsigned b=0;b<8;++b)out.push_back(char(raw>>(8*b)));}
        else {raw=0;for(unsigned b=0;b<8;++b)raw|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*b);
            if(raw>uint64_t(std::numeric_limits<T>::max()))ok=false;
            else v=T(raw);}
    };
    field(next.display_start);field(next.real_start);field(next.scan_len);
    field(next.cursor_start);field(next.line_compare);field(next.compatible_chain4);
    field(next.pel_panning);field(next.hlines_skip);field(next.bytes_skip);
    if(!ok)return false;
    if(encode)bytes.swap(out);else if(install)config=next;
    return true;
}
#endif
