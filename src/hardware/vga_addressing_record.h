#ifndef DOSBOX_VGA_ADDRESSING_RECORD_H
#define DOSBOX_VGA_ADDRESSING_RECORD_H
#include "vga_effective_addressing.h"
#include <cstdint>
#include <limits>
#include <string>
// AD01 semantic IDs are explicit and independent of native enum ordinals.
#define VGA_AD_MODES(X) \
 X(1,M_CGA2) X(2,M_CGA4) X(3,M_EGA) X(4,M_VGA) X(5,M_LIN4) \
 X(6,M_LIN8) X(7,M_LIN15) X(8,M_LIN16) X(9,M_LIN24) X(10,M_LIN32) \
 X(11,M_TEXT) X(12,M_HERC_GFX) X(13,M_HERC_TEXT) X(14,M_CGA16) \
 X(15,M_TANDY2) X(16,M_TANDY4) X(17,M_TANDY16) X(18,M_TANDY_TEXT) \
 X(19,M_AMSTRAD) X(20,M_PC98) X(21,M_PACKED4) X(22,M_DCGA) X(23,M_ERROR)
#define VGA_AD_MODELS(X) \
 X(1,MCH_HERC) X(2,MCH_CGA) X(3,MCH_TANDY) X(4,MCH_PCJR) X(5,MCH_EGA) \
 X(6,MCH_VGA) X(7,MCH_AMSTRAD) X(8,MCH_PC98) X(9,MCH_MCGA) X(10,MCH_MDA) \
 X(11,MCH_3270PC) X(12,MCH_OLIVETTI)
#define VGA_AD_CARDS(X) \
 X(1,SVGA_None) X(2,SVGA_S3Trio) X(3,SVGA_TsengET4K) X(4,SVGA_TsengET3K) \
 X(5,SVGA_ParadisePVGA1A) X(6,SVGA_ATI) X(7,SVGA_DOSBoxIG)
#define VGA_AD_ENCODE(id,value) case value:return id;
#define VGA_AD_DECODE(id,value) case id:out=value;return true;
inline uint8_t VGA_AddressModeId(VGAModes value){switch(value){VGA_AD_MODES(VGA_AD_ENCODE) default:return 0;}}
inline uint8_t VGA_AddressModelId(MachineType value){switch(value){VGA_AD_MODELS(VGA_AD_ENCODE) default:return 0;}}
inline uint8_t VGA_AddressCardId(SVGACards value){switch(value){VGA_AD_CARDS(VGA_AD_ENCODE) default:return 0;}}
inline bool VGA_AddressModeDecode(uint8_t id,VGAModes &out){switch(id){VGA_AD_MODES(VGA_AD_DECODE) default:return false;}}
inline bool VGA_AddressModelDecode(uint8_t id,MachineType &out){switch(id){VGA_AD_MODELS(VGA_AD_DECODE) default:return false;}}
inline bool VGA_AddressCardDecode(uint8_t id,SVGACards &out){switch(id){VGA_AD_CARDS(VGA_AD_DECODE) default:return false;}}
#undef VGA_AD_ENCODE
#undef VGA_AD_DECODE
#undef VGA_AD_MODES
#undef VGA_AD_MODELS
#undef VGA_AD_CARDS
static constexpr size_t VGA_AddressingRecordSize=57;
template<class Draw>
bool VGA_AddressingRecord(std::string &bytes,bool install,bool encode,
    VGA_EffectiveAddressing &effective,Draw &draw) {
    auto next=effective;
    uint8_t source=0,mode=0,model=0,card=0,ega=0;
    uint64_t fields[6]{};
    if(encode){
        switch(next.source){
        case VGA_AddressingSource::Initial:source=1;break;
        case VGA_AddressingSource::Scan:source=2;break;
        case VGA_AddressingSource::Integrated:source=3;break;
        case VGA_AddressingSource::TextColumns:source=4;break;
        default:return false;
        }
        if(source==2){mode=VGA_AddressModeId(next.mode);model=VGA_AddressModelId(next.model);
            card=VGA_AddressCardId(next.card);ega=uint8_t(next.egavga);}
        fields[0]=next.stride;fields[1]=next.scan_len;fields[2]=next.addr_shift;
        fields[3]=next.blocks;fields[4]=next.columns;
    }else{
        if(bytes.size()!=VGA_AddressingRecordSize || bytes.compare(0,4,"AD01"))return false;
        source=uint8_t(bytes[4]);mode=uint8_t(bytes[5]);model=uint8_t(bytes[6]);
        card=uint8_t(bytes[7]);ega=uint8_t(bytes[8]);
        for(unsigned f=0;f<6;++f)for(unsigned b=0;b<8;++b)
            fields[f]|=uint64_t(uint8_t(bytes[9+8*f+b]))<<(8*b);
    }
    // Last word reserved zero. Source-specific canonical inputs prevent ignored
    // or contradictory semantics from being smuggled into an accepted record.
    if(source<1 || source>4 || fields[5])return false;
    for(auto n:fields)if(n>UINT32_MAX)return false;
    if(source!=2 && (mode || model || card || ega || fields[1] || fields[2] || fields[3]))return false;
    if(source!=3 && fields[0])return false;
    if(source!=4 && fields[4])return false;
    next={};
    if(source==2){
        if(!VGA_AddressModeDecode(mode,next.mode) || !VGA_AddressModelDecode(model,next.model) ||
           !VGA_AddressCardDecode(card,next.card) || ega>1)return false;
        const bool expected_ega=next.model==MCH_EGA || next.model==MCH_VGA;
        if(bool(ega)!=expected_ega || fields[2]>2 || fields[1]>1023)return false;
        next.source=VGA_AddressingSource::Scan;next.egavga=bool(ega);
        next.scan_len=Bitu(fields[1]);next.addr_shift=Bitu(fields[2]);next.blocks=Bitu(fields[3]);
    }else if(source==3){next.source=VGA_AddressingSource::Integrated;next.stride=Bitu(fields[0]);}
    else if(source==4){
        if(fields[4]>uint64_t(std::numeric_limits<Bitu>::max())/2)return false;
        next.source=VGA_AddressingSource::TextColumns;next.columns=Bitu(fields[4]);
    }
    const Bitu address=VGA_ReconstructEffectiveAddressing(next);
    if(uint64_t(address)>uint64_t(std::numeric_limits<decltype(draw.address_add)>::max()))return false;
    if(encode){
        std::string out="AD01";
        for(auto n:{source,mode,model,card,ega})out.push_back(char(n));
        for(auto n:fields)for(unsigned b=0;b<8;++b)out.push_back(char(n>>(8*b)));
        bytes.swap(out);return true;
    }
    if(install){draw.address_add=decltype(draw.address_add)(address);effective=next;}
    return true;
}
#endif
