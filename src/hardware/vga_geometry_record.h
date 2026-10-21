#ifndef DOSBOX_VGA_GEOMETRY_RECORD_H
#define DOSBOX_VGA_GEOMETRY_RECORD_H
#include "vga_effective_geometry.h"
#include "vga_addressing_record.h"
#include <cmath>
static constexpr size_t VGA_GeometryRecordSize=137;
// GE03 stores applied logical geometry inputs, not screen_ratio/cache bits.
// Width-zero sentinel is already a logical progress field in VD05 and is not
// normalized by this child's reconstruction into scratch before VD05 import.
template<class Draw>
bool VGA_GeometryRecord(std::string &bytes,bool install,bool encode,
    VGA_EffectiveGeometry &effective,Draw &draw) {
    auto next=effective;
    uint8_t model=0,misc=0,aspect=0,integrated=0,mode=0;
    uint64_t values[16]{};
    if(encode){
        if(!next.valid)return false;
        model=VGA_AddressModelId(next.ratio.model);misc=uint8_t(next.ratio.misc_output);
        mode=VGA_AddressModeId(next.ratio.mode);
        if(next.ratio.misc_output>255)return false;
        aspect=uint8_t(next.ratio.aspect);integrated=uint8_t(next.ratio.svga);
        const Bitu inputs[]={next.width,next.height,next.depth,next.hdend,next.htotal,
            next.hrstart,next.hrend,next.vdend,next.vtotal,next.vrstart,next.vrend,
            next.ratio.width,next.ratio.height,next.ratio.dar_width,next.ratio.dar_height,next.setup_height};
        for(unsigned i=0;i<16;++i)values[i]=inputs[i];
    }else{
        if(bytes.size()!=VGA_GeometryRecordSize || bytes.compare(0,4,"GE03"))return false;
        model=uint8_t(bytes[4]);misc=uint8_t(bytes[5]);aspect=uint8_t(bytes[6]);integrated=uint8_t(bytes[7]);
        mode=uint8_t(bytes[8]);
        for(unsigned i=0;i<16;++i)for(unsigned b=0;b<8;++b)
            values[i]|=uint64_t(uint8_t(bytes[9+8*i+b]))<<(8*b);
    }
    next={};
    if(!VGA_AddressModelDecode(model,next.ratio.model) || !VGA_AddressModeDecode(mode,next.ratio.mode) || aspect>1 || integrated>1)return false;
    for(auto n:values)if(n>UINT32_MAX || n>uint64_t(std::numeric_limits<Bitu>::max()))return false;
    next.valid=true;next.ratio.misc_output=misc;next.ratio.aspect=bool(aspect);next.ratio.svga=bool(integrated);
    Bitu *outputs[]={&next.width,&next.height,&next.depth,&next.hdend,&next.htotal,
        &next.hrstart,&next.hrend,&next.vdend,&next.vtotal,&next.vrstart,&next.vrend,
        &next.ratio.width,&next.ratio.height,&next.ratio.dar_width,&next.ratio.dar_height,&next.setup_height};
    for(unsigned i=0;i<16;++i)*outputs[i]=Bitu(values[i]);
    if(!next.setup_height || !next.width || !next.height || !next.hdend || !next.vdend ||
       next.hrend<next.hrstart || next.vrend<next.vrstart ||
       next.htotal<=next.hrend-next.hrstart || next.vtotal<=next.vrend-next.vrstart)return false;
    if(next.depth!=8 && next.depth!=15 && next.depth!=16 && next.depth!=24 && next.depth!=32)return false;
    // Validate every divisor before the original arithmetic, including optional
    // integrated DAR. Unused native inputs are retained, not normalized away.
    if(integrated && (!next.ratio.height ||
        ((next.ratio.dar_width || next.ratio.dar_height) && !next.ratio.dar_height)))return false;
    const double ratio=VGA_ReconstructEffectiveGeometry(next).screen;
    if(!std::isfinite(ratio) || ratio<=0)return false;
    if(encode){
        if(draw.lines_total!=next.setup_height || draw.height!=next.height || draw.bpp!=next.depth || draw.screen_ratio!=ratio ||
           (draw.width!=0 && draw.width!=next.width))return false;
        std::string out="GE03";
        for(auto n:{model,misc,aspect,integrated,mode})out.push_back(char(n));
        for(auto n:values)for(unsigned b=0;b<8;++b)out.push_back(char(n>>(8*b)));
        bytes.swap(out);return true;
    }
    if(install){VGA_CommitEffectiveGeometry(effective,draw,next,ratio);
        effective.setup_height=next.setup_height;draw.lines_total=next.setup_height;}
    return true;
}
#endif
