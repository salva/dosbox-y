#ifndef DOSBOX_VGA_MAPPING_RECORD_H
#define DOSBOX_VGA_MAPPING_RECORD_H
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
// Raw register/bank inputs used by native VGA memory paths. Does not rebuild
// page mappings or infer derived-register invariants from incomplete owners.
constexpr size_t VGA_MappingRecordSize=4+26*8;
template<class Seq,class Gfx,class Svga>
bool VGA_MappingRecord(std::string &bytes,bool install,bool encode,
    Seq &seq,Gfx &gfx,Svga &svga,unsigned &flags) {
    auto next_seq=seq;auto next_gfx=gfx;auto next_svga=svga;auto next_flags=flags;
    size_t at=4;bool ok=encode || (bytes.size()==VGA_MappingRecordSize && bytes.compare(0,4,"VM01")==0);
    std::string out="VM01";
    auto field=[&](auto &value){
        using T=typename std::remove_reference<decltype(value)>::type;
        uint64_t raw=uint64_t(value);
        if(encode){for(unsigned i=0;i<8;++i)out.push_back(char(raw>>(8*i)));}
        else {
            if(at>bytes.size() || bytes.size()-at<8){ok=false;return;}
            raw=0;for(unsigned i=0;i<8;++i)raw|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);
            if(raw>uint64_t(std::numeric_limits<T>::max())){ok=false;return;}
            value=T(raw);
        }
    };
    field(next_seq.index);
    field(next_seq.reset);
    field(next_seq.clocking_mode);
    field(next_seq.map_mask);
    field(next_seq.character_map_select);
    field(next_seq.memory_mode);
    field(next_gfx.index);
    field(next_gfx.set_reset);
    field(next_gfx.enable_set_reset);
    field(next_gfx.color_compare);
    field(next_gfx.data_rotate);
    field(next_gfx.read_map_select);
    field(next_gfx.mode);
    field(next_gfx.miscellaneous);
    field(next_gfx.color_dont_care);
    field(next_gfx.bit_mask);
    field(next_svga.readStart);
    field(next_svga.writeStart);
    field(next_svga.bankMask);
    field(next_svga.bank_read_full);
    field(next_svga.bank_write_full);
    field(next_svga.bank_read);
    field(next_svga.bank_write);
    field(next_svga.bank_size);
    field(next_svga.bank_mask);
    field(next_flags);
    // Defined VGACMPLX bits in vga.h. Unknown flags cannot be silently lost.
    if(!ok || next_flags>0x1ffu || (!encode && at!=bytes.size()))return false;
    if(encode)bytes.swap(out);
    else if(install){seq=next_seq;gfx=next_gfx;svga=next_svga;flags=next_flags;}
    return true;
}
#endif
