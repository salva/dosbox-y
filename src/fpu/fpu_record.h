#ifndef DOSBOX_FPU_RECORD_H
#define DOSBOX_FPU_RECORD_H
#include <cstdint>
#include <string>
// x86 execution backend uses ten logical bytes in each 16-byte p_regs slot.
// The remaining bytes, inactive double cache and use80 cache are not payload.
// Slot8 is the live effective-address operand; do not discard it as scratch.
inline bool FPU_X86LogicalRecord(std::string &bytes,bool install,bool encode,FPU &state,unsigned char architecture) {
#if C_FPU_X86
    auto next=state;std::string out="FP03";out.push_back(char(architecture));size_t at=5;
    if(!encode && (bytes.size()!=241 || bytes.compare(0,4,"FP03") || uint8_t(bytes[4])!=architecture))return false;
    auto field=[&](uint64_t value,unsigned count){
        if(encode){for(unsigned i=0;i<count;++i)out.push_back(char(value>>(8*i)));return value;}
        uint64_t raw=0;for(unsigned i=0;i<count;++i)raw|=uint64_t(uint8_t(bytes[at++]))<<(8*i);
        return raw;
    };
    for(unsigned i=0;i<9;++i){
        next.p_regs[i].m1=uint32_t(field(next.p_regs[i].m1,4));
        next.p_regs[i].m2=uint32_t(field(next.p_regs[i].m2,4));
        next.p_regs[i].m3=uint16_t(field(next.p_regs[i].m3,2));
        const auto tag=field(next.regvalid[i]?0:3,1);
        if(tag!=0 && tag!=3)return false;
        next.regvalid[i]=(tag==0);
        next.p_regs[i].d1=0;next.p_regs[i].d2=0;
    }
    next.cw.reg=uint16_t(field(next.cw.reg,2));next.sw.reg=uint16_t(field(next.sw.reg,2));
    for(auto &reg:next.xmmreg)for(auto &value:reg.u32)value=uint32_t(field(value,4));
    next.mxcsr=uint32_t(field(next.mxcsr,4));
    const auto denormal=field(next.ea_denormal?1:0,1);
    if(denormal>1)return false;
    next.ea_denormal=bool(denormal);
    if(encode)bytes.swap(out);else if(install)state=next;
    return true;
#else
    // Other arithmetic backends have different active representations. Do not
    // silently serialize the x86 view or claim cross-backend qualification.
    (void)bytes;(void)install;(void)encode;(void)state;return false;
#endif
}
#endif
