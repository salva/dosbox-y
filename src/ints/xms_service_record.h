#ifndef DOSBOX_XMS_SERVICE_RECORD_H
#define DOSBOX_XMS_SERVICE_RECORD_H
#include <string>
#include <cstdint>
// XS04 active-service envelope: HMA application ownership, UMB availability and
// initialization, guest callback entry address/slot, XA01, XH01, MAL1, DOS-owned DMG1 witness. No native
// callback object or function pointer is persisted. Configuration is described
// separately. Callback reconstruction is a required install prerequisite.
inline bool XMS_ServiceParts(std::string &bytes,bool encode,bool &hma,bool &umb,
                            bool &initialized,uint32_t &callback,uint16_t &slot,std::string (&parts)[4]) {
    if(encode){
        if(!callback || !slot)return false;
        std::string out="XS04";
        out.push_back(hma?1:0);out.push_back(umb?1:0);out.push_back(initialized?1:0);
        auto word=[&](uint32_t v){for(unsigned i=0;i<4;++i)out.push_back(char(v>>(8*i)));};
        word(callback);out.push_back(char(slot));out.push_back(char(slot>>8));
        for(const auto &part:parts){if(part.size()>UINT32_MAX)return false;word(uint32_t(part.size()));}
        for(const auto &part:parts)out+=part;
        bytes.swap(out);return true;
    }
    if(bytes.size()<29 || bytes.compare(0,4,"XS04"))return false;
    for(unsigned i=4;i<7;++i)if(uint8_t(bytes[i])>1)return false;
    auto word=[&](size_t at){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(uint8_t(bytes[at+i]))<<(8*i);return v;};
    // Validate the entire envelope before copying any child. A malformed late
    // length is a plain refusal even when earlier valid children need allocation.
    size_t at=29;uint32_t sizes[4];
    for(unsigned i=0;i<4;++i){sizes[i]=word(13+4*i);
        if(sizes[i]>bytes.size()-at)return false;at+=sizes[i];}
    if(at!=bytes.size() || !word(7))return false;
    const uint16_t saved_slot=uint16_t(uint8_t(bytes[11]))|(uint16_t(uint8_t(bytes[12]))<<8);
    if(!saved_slot)return false;
    std::string decoded[4];at=29;
    for(unsigned i=0;i<4;++i){decoded[i]=bytes.substr(at,sizes[i]);at+=sizes[i];}
    hma=bytes[4]!=0;umb=bytes[5]!=0;initialized=bytes[6]!=0;callback=word(7);slot=saved_slot;
    for(unsigned i=0;i<4;++i)parts[i].swap(decoded[i]);return true;
}
#endif
