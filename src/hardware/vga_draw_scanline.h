#ifndef DOSBOX_VGA_DRAW_SCANLINE_H
#define DOSBOX_VGA_DRAW_SCANLINE_H
#include "vga_draw_bundle.h"
#include "vga_scanline.h"
#include "vga_producer_history.h"
#include "vga_text_recurrence.h"
#include "vga_latch.h"
#include "vga_config_record.h"
#include "vga_mapping_record.h"
// Joint commit of draw state and producer-specific scanline reconstruction.
// All parsing/allocation precedes the first live mutation. Not full VGA state.
template<class Draw,class Config,class Seq,class Gfx,class Svga>
bool VGA_DrawScanlineRecord(std::string &bytes,bool install,bool encode,Draw &draw,
    uint8_t *memory,size_t memory_size,bool planar,double &fps,double &base,
    int &frames,uint8_t &handler,uint8_t *&line,unsigned &size,float &retrace,
    Bitu (&temp)[643],uint32_t (&masks)[2],uint8_t &background,uint32_t &latch,Config &config,Seq &seq,Gfx &gfx,Svga &svga,unsigned &flags,unsigned native_mode,bool supermegazeux,unsigned source_width,const unsigned *pixel_shifts=nullptr) {
    std::string bundle,scanline,latch_bytes,config_bytes,mapping_bytes;
    // This adapter still serves planar legacy continuation tests. Supply the
    // actual backing/selector context required by the common draw codec; null
    // context would reject every planar capture before reaching the producer.
    const VGA_PlanarFontInputs fonts{uint32_t(draw.planar_mask),seq.character_map_select,true};
    // Linear and translated producers overwrite consumed scratch from VRAM.
    // Other producers retain provisional VL01 until their logical content is
    // implemented; this dispatch does not qualify those paths or the profile.
    auto scratch_draw=draw;
    auto scratch=[&](std::string &record,bool apply,bool save,uint8_t *&storage,
                     unsigned &capacity,float &filter,uint8_t id) {
        return VGA_ProducerHistoryRecord(record,apply,save,storage,capacity,filter,
            id,scratch_draw,source_width,pixel_shifts,true);
    };
    if(encode){
        if(masks[1]!=0 && masks[1]!=UINT32_MAX)return false;
        if(!VGA_DrawBundleRecord(bundle,false,true,draw,memory,memory_size,planar,
                fps,base,frames,handler,static_cast<Draw*>(nullptr),&fonts) ||
           !scratch(scanline,false,true,line,size,retrace,handler) ||
           !VGA_LatchRecord(latch_bytes,false,true,latch) ||
           !VGA_ConfigRecord(config_bytes,false,true,config) ||
           !VGA_MappingRecord(mapping_bytes,false,true,seq,gfx,svga,flags))return false;
        std::string out="VC45";
        for(unsigned i=0;i<4;++i)out.push_back(char(native_mode>>(8*i)));
        // CGA composite scratch is overwritten before use; never archive it.
        // FontMask[0] is constant all-ones in the renderer, not machine state.
        // Keep mask[1]: latched at text-frame setup, not necessarily derivable
        // from a subsequently changed blinking register at this instant.
        for(unsigned i=0;i<4;++i)out.push_back(char(masks[1]>>(8*i)));
        out.push_back(char(background));
        out.push_back(char(supermegazeux));
        const uint64_t length=bundle.size();
        for(unsigned i=0;i<8;++i)out.push_back(char(length>>(8*i)));
        out+=bundle;out+=scanline;out+=latch_bytes;out+=config_bytes;out+=mapping_bytes;bytes.swap(out);return true;
    }
    constexpr size_t config_size=4+26*8;
    constexpr size_t mapping_size=VGA_MappingRecordSize;
    constexpr size_t prefix=8+4+1+1;
    if(bytes.size()<prefix+16+config_size+mapping_size || bytes.compare(0,4,"VC45")!=0)return false;
    uint32_t captured_mode=0;
    for(unsigned i=0;i<4;++i)captured_mode|=uint32_t(static_cast<unsigned char>(bytes[4+i]))<<(8*i);
    // Mode owns more configuration than this partial record can restore.
    // Refuse before allocation/publication rather than reinterpret backing.
    if(captured_mode!=native_mode)return false;
    uint32_t next_masks[2]={0xffffffff,0};
    size_t cursor=8;
    for(unsigned i=0;i<4;++i)
        next_masks[1]|=uint32_t(static_cast<unsigned char>(bytes[cursor++]))<<(8*i);
    if(next_masks[1]!=0 && next_masks[1]!=UINT32_MAX)return false;
    const uint8_t next_background=static_cast<uint8_t>(bytes[cursor++]);
    // Machine configuration selects a different handler17 continuation. It is
    // not a mutable attribute register and cannot be silently inherited from
    // the destination. Reject inconsistency before allocation or any store.
    const uint8_t captured_supermegazeux=static_cast<uint8_t>(bytes[cursor++]);
    if(captured_supermegazeux>1 || bool(captured_supermegazeux)!=supermegazeux)return false;
    uint64_t length=0;
    for(unsigned i=0;i<8;++i)length|=uint64_t(static_cast<unsigned char>(bytes[prefix+i]))<<(8*i);
    if(length>bytes.size()-prefix-16-config_size-mapping_size)return false;
    bundle=bytes.substr(prefix+8,size_t(length));scanline=bytes.substr(prefix+8+size_t(length),bytes.size()-prefix-16-config_size-mapping_size-size_t(length));
    latch_bytes=bytes.substr(bytes.size()-mapping_size-config_size-8,8);
    config_bytes=bytes.substr(bytes.size()-mapping_size-config_size,config_size);
    mapping_bytes=bytes.substr(bytes.size()-mapping_size);
    auto next_seq=seq;auto next_gfx=gfx;auto next_svga=svga;unsigned next_flags=flags;
    if(!VGA_MappingRecord(mapping_bytes,true,false,next_seq,next_gfx,next_svga,next_flags))return false;
    auto next_config=config;
    if(!VGA_ConfigRecord(config_bytes,true,false,next_config))return false;
    uint32_t next_latch=latch;
    if(!VGA_LatchRecord(latch_bytes,true,false,next_latch))return false;
    // Bundle owns stable producer identity. Validate it and all logical children
    // before dispatching scratch schema; malformed bytes cannot choose a codec.
    if(!VGA_DrawBundleRecord(bundle,false,false,draw,memory,memory_size,planar,
                            fps,base,frames,handler,&scratch_draw,&fonts))return false;
    const uint8_t captured_handler=uint8_t(bundle[4]);
    if(!scratch(scanline,false,false,line,size,retrace,captured_handler))return false;
    if(!install)return VGA_DrawBundleRecord(bundle,false,false,draw,memory,memory_size,
                                            planar,fps,base,frames,handler,static_cast<Draw*>(nullptr),&fonts);
    uint8_t *next_line=nullptr;unsigned next_size=0;float next_retrace=0;
    if(!scratch(scanline,true,false,next_line,next_size,next_retrace,captured_handler))return false;
    std::unique_ptr<uint8_t,decltype(&std::free)> staged(next_line,&std::free);
    if(!VGA_DrawBundleRecord(bundle,true,false,draw,memory,memory_size,planar,
                            fps,base,frames,handler,static_cast<Draw*>(nullptr),&fonts))return false;
    std::free(line);line=staged.release();size=next_size;retrace=next_retrace;
    std::memset(temp,0,sizeof(temp));std::memcpy(masks,next_masks,sizeof(masks));
    background=next_background;latch=next_latch;config=next_config;
    seq=next_seq;gfx=next_gfx;svga=next_svga;flags=next_flags;
    return true;
}
#endif
