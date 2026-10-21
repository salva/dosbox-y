#ifndef DOSBOX_VGA_TEXT_RECURRENCE_H
#define DOSBOX_VGA_TEXT_RECURRENCE_H
#include <cstdint>
#include <cstring>
#include <string>
#include "vga_scanline_storage.h"
// Resolve a byte from the source packed-RGBA word using a destination word.
// Coordinates are within a pixel, not an unaligned word starting at the byte.
// No storage access or mutation: the caller owns producer/output lifetime.
inline bool VGA_TextSourceByte(uint32_t pixel, unsigned source_byte,
    const unsigned (&source_shifts)[4],
    const unsigned (&destination_shifts)[4], uint8_t &value) {
    if (source_byte >= 4) return false;
    for (const auto *shifts : {source_shifts, destination_shifts}) {
        unsigned used = 0;
        for (unsigned c = 0; c < 4; ++c) {
            const unsigned shift = shifts[c];
            if (shift > 24 || shift % 8 || (used & (1u << (shift / 8))))
                return false;
            used |= 1u << (shift / 8);
        }
    }
    for (unsigned c = 0; c < 4; ++c) {
        if (source_shifts[c] == source_byte * 8) {
            value = uint8_t(pixel >> destination_shifts[c]);
            return true;
        }
    }
    return false;
}
// Explicit continuation context. This is not global state: the machine owner
// must retain it across producer calls and reconcile all other scratch writers.
// Source packed-word shifts are expressed in numeric byte order.
struct VGA_TextFeedback {
    unsigned source_shifts[4] = {16,8,0,24};
    uint8_t nibble = 0;
};
// Synchronize after a uniform 32-bit logical pixel writer (for example blank
// fill). The source byte coordinate may name any channel of that pixel.
// The writer's destination pixel is observed, not rewritten/normalized.
inline bool VGA_TextFeedbackFromPixel(VGA_TextFeedback &feedback,
    unsigned draw_width, uint32_t pixel,
    const unsigned (&destination_shifts)[4]) {
    if (!draw_width) return false;
    uint8_t value = 0;
    if (!VGA_TextSourceByte(pixel, (draw_width & ~1u) & 3u,
            feedback.source_shifts, destination_shifts, value)) return false;
    feedback.nibble = value & 15;
    return true;
}
// Observe a packed32 scratch writer after output mutation. No normalization or
// memory stores: the caller must identify the writer's actual storage/layout.
inline bool VGA_TextFeedbackObserve(VGA_TextFeedback &feedback,
    unsigned width, const uint8_t *storage, size_t capacity,
    const unsigned (&destination_shifts)[4]) {
    const size_t coordinate = size_t(16) + (width & ~1u);
    const size_t pixel_offset = coordinate & ~size_t(3);
    if (!width || !storage || pixel_offset > capacity || capacity-pixel_offset < 4)
        return false;
    uint32_t pixel = 0;
    std::memcpy(&pixel, storage+pixel_offset, sizeof(pixel));
    return VGA_TextFeedbackFromPixel(feedback,width,pixel,destination_shifts);
}
// Scoped SBCS wrapper continuation: only the low nibble not necessarily emitted
// by the next glyph producer. This is not a replacement for the full VGA owner.
// Width is logical draw geometry, not native capacity; common renderer width
// separately owns reconstruction allocation. Caller must qualify the consumer.
inline bool VGA_TextRecurrenceRecord(std::string &bytes,bool install,bool encode,
    unsigned draw_width,unsigned source_width,uint8_t *line,unsigned capacity) {
    unsigned required=0;
    if(!draw_width || draw_width>source_width ||
       !VGA_ScanlineStorageSize(source_width,required))
        return false;
    const size_t tail=size_t(16)+(draw_width&~1u);
    if(tail>=required)return false;
    // Decode preflight describes source logical coordinates, not destination
    // allocation/acquisition state. Only actual byte access requires storage.
    if((encode || install) && (!line || capacity<required))return false;
    if(encode){
        std::string out="VT01";
        for(unsigned n:{draw_width,source_width})
            for(unsigned b=0;b<4;++b)out.push_back(char(n>>(8*b)));
        out.push_back(char(line[tail]&15));bytes.swap(out);return true;
    }
    if(bytes.size()!=13 || bytes.compare(0,4,"VT01"))return false;
    unsigned widths[2]={};
    for(unsigned j=0;j<2;++j)for(unsigned b=0;b<4;++b)
        widths[j]|=unsigned(uint8_t(bytes[4+j*4+b]))<<(8*b);
    const uint8_t nibble=uint8_t(bytes[12]);
    if(widths[0]!=draw_width || widths[1]!=source_width || nibble>15)return false;
    // The high nibble is unconsumed by the scoped recurrence. Preserve it;
    // storage reconstruction/other consumers remain the containing owner's job.
    if(install)line[tail]=uint8_t((line[tail]&0xf0)|nibble);
    return true;
}
// VT02 extends the scoped recurrence with the observable final pixel left
// untouched by odd-width wrapper expansion. Channel coordinates are supplied
// by the backend adapter, never stored as native masks/padding in the record.
// This adapter is deliberately lossless only for packed RGBA8888 permutations.
inline bool VGA_TextOutputRecurrenceRecord(std::string &bytes,bool install,bool encode,
    unsigned draw_width,unsigned source_width,uint8_t *line,unsigned capacity,
    unsigned red,unsigned green,unsigned blue,unsigned alpha) {
    if(draw_width<4)return false; // wrapper expansion has no stores below4
    const unsigned shifts[4]={red,green,blue,alpha};
    unsigned used=0;
    for(unsigned shift:shifts){
        if(shift>24 || shift%8 || (used&(1u<<(shift/8))))return false;
        used|=1u<<(shift/8);
    }
    // Validate common geometry and storage through the original nibble owner.
    std::string nibble;
    if(encode){
        if(!VGA_TextRecurrenceRecord(nibble,false,true,draw_width,source_width,line,capacity))return false;
        std::string out=nibble;out.replace(0,4,"VT02");
        if(draw_width&1u){
            uint32_t pixel=0;
            std::memcpy(&pixel,line+16+size_t(draw_width-1)*4,4);
            for(unsigned shift:shifts)out.push_back(char(pixel>>shift));
        }
        bytes.swap(out);return true;
    }
    const size_t length=(draw_width&1u)?17:13;
    if(bytes.size()!=length || bytes.compare(0,4,"VT02"))return false;
    nibble=bytes.substr(0,13);nibble.replace(0,4,"VT01");
    if(!VGA_TextRecurrenceRecord(nibble,false,false,draw_width,source_width,nullptr,0))return false;
    // Validate every child before any store, including required destination.
    unsigned required=0;
    if(!VGA_ScanlineStorageSize(source_width,required))return false;
    if(install && (!line || capacity<required))return false;
    uint32_t pixel=0;
    if(draw_width&1u)for(unsigned c=0;c<4;++c)
        pixel|=uint32_t(uint8_t(bytes[13+c]))<<shifts[c];
    if(install){
        if(!VGA_TextRecurrenceRecord(nibble,true,false,draw_width,source_width,line,capacity))return false;
        if(draw_width&1u)std::memcpy(line+16+size_t(draw_width-1)*4,&pixel,4);
    }
    return true;
}
#endif
