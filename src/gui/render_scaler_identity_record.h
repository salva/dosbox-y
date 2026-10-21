#ifndef DOSBOX_RENDER_SCALER_IDENTITY_RECORD_H
#define DOSBOX_RENDER_SCALER_IDENTITY_RECORD_H
#include <string>
#include <cstdint>
#include <cstring>
#include <cmath>
// Bounded logical unscaled/double-width normal Random capability. Native
// callbacks are reconstructed from logical geometry by the owning adapter.
// Other implementations refuse;
// no function address or cache bytes cross this interface.
template<class State,class Table>
bool RENDER_ScalerIdentityRecord(std::string &bytes,bool install,bool encode,
    State &state,const Table &random) {
    const unsigned in=unsigned(state.scale.inMode);
    // Decode validates the captured capability, not the unrelated destination
    // decoder. Backend-neutral format selection remains a separate join duty.
    const unsigned out=encode?unsigned(state.scale.outMode):(bytes.size()>5?uint8_t(bytes[5]):4);
    if(out>=4 || (encode && state.scale.complexHandler))return false;
    const unsigned derived_in=state.src.bpp==8?0:state.src.bpp==15?1:state.src.bpp==16?2:state.src.bpp==32?3:4;
    if(encode){
        // Capture and import share the logical allocator envelope. Refuse before
        // replacing caller bytes rather than emit a record preflight will reject.
        const unsigned pixel_bytes=state.src.bpp==32?4:
            (state.src.bpp==15 || state.src.bpp==16?2:1);
        if(!state.src.width || !state.src.height ||
           state.src.width>65536/pixel_bytes || state.src.height>8192 ||
           !std::isfinite(state.src.fps) || state.src.fps<0)return false;
        if(derived_in>=4 || !random[derived_in][out])return false;
        if(in!=derived_in)return false;
        if(state.scale.lineHandler!=random[in][out])return false;
        const auto pal=state.scale.linePalHandler;
        if(pal && (in!=0 || !random[4][out] || pal!=random[4][out]))return false;
        std::string record="RI07";record.push_back(char(in));record.push_back(char(out));record.push_back(char(pal!=nullptr));
        // Native simple scalers consume width directly; mode identity alone
        // cannot guard a destination with different source geometry.
        for(auto value:{uint64_t(state.src.width),uint64_t(state.src.height),uint64_t(state.src.bpp)})
            for(unsigned b=0;b<8;++b)record.push_back(char(value>>(8*b)));
        record.push_back(char(state.src.dblw));record.push_back(char(state.src.dblh));
        static_assert(sizeof(state.src.fps)==4,"native fps requires binary32 storage");
        uint32_t fps=0;std::memcpy(&fps,&state.src.fps,4);
        for(unsigned b=0;b<4;++b)record.push_back(char(fps>>(8*b)));
        bytes.swap(record);return true;
    }
    if(bytes.size()!=37 || bytes.compare(0,4,"RI07") ||
       static_cast<unsigned char>(bytes[4])>=4 || static_cast<unsigned char>(bytes[5])>=4 ||
       static_cast<unsigned char>(bytes[6])>1)return false;
    uint64_t geometry[3]{};
    for(unsigned f=0;f<3;++f)for(unsigned b=0;b<8;++b)
        geometry[f]|=uint64_t(static_cast<unsigned char>(bytes[7+f*8+b]))<<(8*b);
    // Logical source geometry is authority, not a requirement that the
    // destination already be running the source mode. Match allocator bounds.
    const unsigned next_in=geometry[2]==8?0:geometry[2]==15?1:geometry[2]==16?2:geometry[2]==32?3:4;
    const unsigned pixel_bytes=geometry[2]==32?4:(geometry[2]==15 || geometry[2]==16?2:1);
    if(!geometry[0] || !geometry[1] || geometry[0]>65536/pixel_bytes ||
       geometry[1]>8192 || next_in>=4 || uint8_t(bytes[4])!=next_in ||
       !random[next_in][out] || uint8_t(bytes[31])>1 || uint8_t(bytes[32])>1)return false;
    uint32_t captured_fps=0;
    for(unsigned b=0;b<4;++b)captured_fps|=uint32_t(static_cast<unsigned char>(bytes[33+b]))<<(8*b);
    float fps=0;std::memcpy(&fps,&captured_fps,4);
    if(!std::isfinite(fps) || fps<0)return false;
    const bool pal=bytes[6]!=0;
    if(pal && (next_in!=0 || !random[4][out]))return false;
    if(install){
        // Same arithmetic as RENDER_Reset: count native words compared per
        // input scanline. Never restore the source process's word count.
        state.src.width=decltype(state.src.width)(geometry[0]);
        state.src.height=decltype(state.src.height)(geometry[1]);
        state.src.bpp=decltype(state.src.bpp)(geometry[2]);
        state.src.dblw=bytes[31]!=0;state.src.dblh=bytes[32]!=0;state.src.fps=fps;
        state.src.start=(state.src.width*pixel_bytes)/sizeof(uintptr_t);
        // Normal scaler loops consume source-width blocks, not destination
        // startup geometry. These derived counters are intentionally not wire state.
        state.scale.blocks=state.src.width/SCALER_BLOCKSIZE;
        state.scale.lastBlock=state.src.width%SCALER_BLOCKSIZE;
        state.scale.inMode=decltype(state.scale.inMode)(next_in);
        state.scale.outMode=decltype(state.scale.outMode)(out);
        state.scale.complexHandler=nullptr;
        state.scale.lineHandler=random[next_in][out];state.scale.linePalHandler=pal?random[4][out]:nullptr;}
    return true;
}
#endif
