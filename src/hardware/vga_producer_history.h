#ifndef DOSBOX_VGA_PRODUCER_HISTORY_H
#define DOSBOX_VGA_PRODUCER_HISTORY_H
#include "vga_scanline.h"
#include "vga_text_recurrence.h"
// Producer-specific logical history/reconstruction shared by strict draw owners.
// No register/configuration/page installation. Unclassified legacy fallback is
// explicit: a logical caller must deny it, never archive raw scratch silently.
// Current logical variants carry the same finite binary32 recurrence as TF02.
// Compare exact bits, including signed zero; never normalize conflicting input.
inline bool VGA_ProducerFilterMatches(const std::string &record,float filter) {
    size_t at=0;
    if(record.size()==12 && !record.compare(0,4,"VL02"))at=8;
    else if(record.size()>=16 && !record.compare(0,4,"VL05") &&
            !record.compare(4,4,"VL02"))at=12;
    else return false;
    uint32_t expected=0,actual=0;std::memcpy(&expected,&filter,4);
    for(unsigned b=0;b<4;++b)actual|=uint32_t(uint8_t(record[at+b]))<<(8*b);
    return actual==expected;
}
template<class Draw>
bool VGA_ProducerHistoryRecord(std::string &record,bool apply,bool save,
    uint8_t *&storage,unsigned &capacity,float &filter,uint8_t id,
    const Draw &scratch_draw,unsigned source_width,const unsigned *pixel_shifts,
    bool allow_legacy_scratch) {
        // A linear producer overwrites its own row, but later text can consume
        // historical bytes beyond that row. Preserve the same bounded text
        // recurrence for packed32 scanout, not the linear scratch cache.
        if(id==17 || ((id==8 || id==9 || id==13 || id==18) && scratch_draw.bpp==32 && scratch_draw.width>=4)){
            if((id==8 || id==9) && uint64_t(scratch_draw.line_length)>uint64_t(source_width)*4)return false;
            if(id==9 && scratch_draw.line_length%4)return false;
            if(id==18 && (scratch_draw.line_length%16 ||
               uint64_t(scratch_draw.line_length)+16>uint64_t(source_width)*4+1024))return false;
            if(id==13){
                unsigned required=0;
                if(!VGA_ScanlineStorageSize(source_width,required) ||
                   (uint64_t(scratch_draw.width)+64)*4>required)return false;
            }
            const unsigned shifts[4]={pixel_shifts?pixel_shifts[0]:16,
                pixel_shifts?pixel_shifts[1]:8,pixel_shifts?pixel_shifts[2]:0,
                pixel_shifts?pixel_shifts[3]:24};
            std::string allocation,history;
            if(save){
                if(!VGA_RebuiltScanlineRecord(allocation,false,true,storage,capacity,filter,source_width) ||
                   !VGA_TextOutputRecurrenceRecord(history,false,true,unsigned(scratch_draw.width),source_width,storage,capacity,shifts[0],shifts[1],shifts[2],shifts[3]))return false;
                // Ordinary text exposes offset64, while wrapper exposes16.
                // An odd final pixel beyond complete glyphs survives both.
                if(unsigned(scratch_draw.width)&1u){
                    const size_t offset=64+(size_t(scratch_draw.width)-1)*4;
                    if(offset>capacity || capacity-offset<4)return false;
                    uint32_t pixel=0;std::memcpy(&pixel,storage+offset,4);
                    for(unsigned shift:shifts)history.push_back(char(pixel>>shift));
                }
                record="VL05"+allocation+history;return true;
            }
            if(record.size()<16 || record.compare(0,4,"VL05"))return false;
            allocation=record.substr(4,12);history=record.substr(16);
            std::string ordinary;
            if(unsigned(scratch_draw.width)&1u){
                if(history.size()!=21)return false;
                ordinary=history.substr(17);history.resize(17);
            }
            if(!VGA_RebuiltScanlineRecord(allocation,false,false,storage,capacity,filter,source_width) ||
               !VGA_TextOutputRecurrenceRecord(history,false,false,unsigned(scratch_draw.width),source_width,nullptr,0,shifts[0],shifts[1],shifts[2],shifts[3]))return false;
            if(!apply)return true;
            uint8_t *next=nullptr;unsigned next_capacity=0;float next_filter=filter;
            if(!VGA_RebuiltScanlineRecord(allocation,true,false,next,next_capacity,next_filter,source_width))return false;
            if(!VGA_TextOutputRecurrenceRecord(history,true,false,unsigned(scratch_draw.width),source_width,next,next_capacity,shifts[0],shifts[1],shifts[2],shifts[3])){std::free(next);return false;}
            if(!ordinary.empty()){
                const size_t offset=64+(size_t(scratch_draw.width)-1)*4;
                if(offset>next_capacity || next_capacity-offset<4){std::free(next);return false;}
                uint32_t pixel=0;for(unsigned c=0;c<4;++c)pixel|=uint32_t(uint8_t(ordinary[c]))<<shifts[c];
                std::memcpy(next+offset,&pixel,4);
            }
            std::free(storage);storage=next;capacity=next_capacity;filter=next_filter;return true;
        }
        if(id==8 || id==9 || id==18){
            unsigned required=0;
            if(!VGA_ScanlineStorageSize(source_width,required))return false;
            // Translation writes whole32-bit pixels. CRTC writes groups of4
            // and may expose phase0..3, requiring up to one extra group.
            const uint64_t length=uint64_t(scratch_draw.line_length);
            if(length>required || (id==9 && length%4) ||
               (id==18 && (length%16 || length+16>required)))return false;
            return VGA_RebuiltScanlineRecord(record,apply,save,storage,capacity,filter,source_width);
        }
        if(id==11 || id==12 || id==13){
            unsigned required=0;
            const unsigned pixel_bytes=id==11?1:id==12?2:4;
            // Active cursor copies the complete base row before transparent/XOR
            // stores. Reserve its bounded64-pixel overdraw, not prior scratch.
            if(!scratch_draw.width || scratch_draw.width>source_width ||
               !VGA_ScanlineStorageSize(source_width,required) ||
               (uint64_t(scratch_draw.width)+64)*pixel_bytes>required)return false;
            return VGA_RebuiltScanlineRecord(record,apply,save,storage,capacity,filter,source_width);
        }
        if(id==1 || id==3 || id==4){
            unsigned required=0;
            const unsigned pixels_per_block=id==3?4:8;
            // Lookup expansion emits a complete row from current VRAM.
            if(!VGA_ScanlineStorageSize(source_width,required) || !scratch_draw.blocks ||
               uint64_t(scratch_draw.blocks)*pixels_per_block>source_width)return false;
            return VGA_RebuiltScanlineRecord(record,apply,save,storage,capacity,filter,source_width);
        }
        if(id==6 || id==7){
            unsigned required=0;
            // Both packed nibble producers emit exactly4 bytes per block;
            // doubled mode repeats each pixel rather than consuming scratch.
            if(!VGA_ScanlineStorageSize(source_width,required) || !scratch_draw.blocks ||
               uint64_t(scratch_draw.blocks)*4>source_width)return false;
            return VGA_RebuiltScanlineRecord(record,apply,save,storage,capacity,filter,source_width);
        }
        if(id==5){
            unsigned required=0;
            // CGA16 reconstructs recurrence[1..642] from current VRAM each
            // call and emits eight bytes per block starting at recurrence[2].
            // Index zero is never consumed. No prior TempLine byte is read.
            if(!VGA_ScanlineStorageSize(source_width,required) || !scratch_draw.blocks ||
               scratch_draw.blocks>80 || uint64_t(scratch_draw.blocks)*8>source_width)return false;
            return VGA_RebuiltScanlineRecord(record,apply,save,storage,capacity,filter,source_width);
        }
        if(id==15){
            unsigned required=0;
            // All Hercules8 mode branches write each complete eight-pixel
            // cell from current font/attributes before cursor overwrite.
            if(!VGA_ScanlineStorageSize(source_width,required) || !scratch_draw.blocks ||
               uint64_t(scratch_draw.blocks)*8>source_width)return false;
            return VGA_RebuiltScanlineRecord(record,apply,save,storage,capacity,filter,source_width);
        }
        if(id==14){
            unsigned required=0;
            if(!VGA_ScanlineStorageSize(source_width,required))return false;
            const uint64_t cells=uint64_t(scratch_draw.blocks), pixels=cells*8;
            // Text wrap input lives in upper half; row and input must not
            // overlap, and both must fit the common reconstructed allocation.
            if(!cells || pixels>source_width || pixels>required/2 ||
               cells*2>required-required/2)return false;
            return VGA_RebuiltScanlineRecord(record,apply,save,storage,capacity,filter,source_width);
        }
        return allow_legacy_scratch && VGA_ScanlineRecord(record,apply,save,storage,capacity,filter);
}
#endif
