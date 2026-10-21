#ifndef DOSBOX_VGA_PLANAR_COMPOSITION_H
#define DOSBOX_VGA_PLANAR_COMPOSITION_H
#include <string>
#include <cstdint>
#include <functional>
#include "vga_font_reconstruction.h"
#include "vga_dac_logical_record.h"
#include "../gui/render_palette_record.h"
// Stopped-owner composition, not complete VGA qualification. Backing callback
// owns VRAM/registers; draw callback borrows backing. Caller owns fatal disposal
// after any install failure: this primitive does not promise rollback.
// VJ14 semantic child paths (also used by describeFileMachine): crtc,
// dac, backing(VP07), draw(JD04), renderer.palette, renderer.frame,
// renderer.phase, renderer.mode, renderer.dispatch, renderer.raster(RR01).
// JD04 child paths: draw.frame(TF02), draw.feedback(VH02), draw.producer
// (VL02/VL05), draw.bundle(VB19). RR01 children: renderer.raster.source,
// renderer.raster.lines, renderer.raster.progress. These names identify slots,
// not ZIP entries or additional installers. Container framing bounds them.
template<class Backing,class Draw,class Crtc,class Dac,class Renderer,class Frame,class Phase,class Mode,class PalettePreflight,class Dispatch,class DispatchPreflight,class RenderRaster>
bool VGA_PlanarComposition(std::string &bytes,bool install,bool encode,
    uint32_t planar_mask,bool vga,Backing backing,Draw draw,Crtc controller_codec,Dac palette_codec,Renderer renderer_codec,Frame frame_codec,Phase phase_codec,Mode mode_codec,PalettePreflight palette_preflight,Dispatch dispatch_codec,DispatchPreflight dispatch_preflight,RenderRaster raster_codec,std::function<bool()> *prepared=nullptr,
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_crtc={},
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_dac={},
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_frame={},
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_dispatch={},
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_palette={},
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_mode={},
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_backing={},
    std::function<bool(const std::string &,const std::string &,const std::string &,std::function<bool()> &)> prepare_raster={},
    std::function<bool(const std::string &,const VGA_PlanarFontInputs &,std::function<bool()> &)> prepare_draw={},
    std::function<bool(const std::string &,std::function<bool()> &)> prepare_phase={}) {
    std::string memory,raster,controller,palette,presentation,frame,phase,mode,dispatch,render_raster;
    auto inputs=[&](VGA_PlanarFontInputs &fonts) {
        // VP07 prefix: magic,size,decoder mask,logical mode,VR01; selector at30.
        if(memory.size()<177 || memory.compare(0,4,"VP07") ||
           memory.compare(13,4,"VR01") || memory.compare(22,4,"VS01"))return false;
        fonts={planar_mask,static_cast<uint8_t>(memory[30]),vga};
        // RI07 owns the saved renderer input width, not destination setup.
        if(mode.size()!=37 || mode.compare(0,4,"RI07"))return false;
        uint64_t width=0;for(unsigned b=0;b<8;++b)width|=uint64_t(uint8_t(mode[7+b]))<<(8*b);
        if(!width || width>65536)return false;
        fonts.source_width=uint32_t(width);
        return true;
    };
    VGA_PlanarFontInputs fonts{};
    if(encode){
        if(!dispatch_codec(dispatch,false,true) || dispatch.size()!=5 || !mode_codec(mode,false,true) || mode.size()!=37 || !phase_codec(phase,false,true) || !frame_codec(frame,false,true) ||
           !renderer_codec(presentation,false,true) || presentation.size()!=RENDER_PaletteRecordSize ||
           !palette_codec(palette,false,true) || palette.size()!=VGA_DacLogicalRecordSize ||
           !controller_codec(controller,false,true) || controller.size()!=31 ||
           !backing(memory,false,true) || !inputs(fonts) ||
           !draw(raster,false,true,fonts) || !raster_codec(render_raster,false,true,mode,phase))return false;
        std::string out="VJ14";
        const uint64_t size=memory.size();
        for(unsigned i=0;i<8;++i)out.push_back(char(size>>(8*i)));
        out+=controller;out+=palette;out+=presentation;
        const uint64_t frame_size=frame.size();
        for(unsigned i=0;i<8;++i)out.push_back(char(frame_size>>(8*i)));
        out+=frame;
        const uint64_t phase_size=phase.size();
        for(unsigned i=0;i<8;++i)out.push_back(char(phase_size>>(8*i)));
        out+=phase;out+=mode;out+=dispatch;
        for(unsigned b=0;b<8;++b)out.push_back(char(uint64_t(render_raster.size())>>(8*b)));
        out+=render_raster;out+=memory;out+=raster;
        // Encoding children separately does not establish joined admission.
        // Use the identical detached import preflight before exposing bytes;
        // in particular dispatch must be supported by the saved mode.
        if(!VGA_PlanarComposition(out,false,false,planar_mask,vga,backing,draw,
            controller_codec,palette_codec,renderer_codec,frame_codec,phase_codec,
            mode_codec,palette_preflight,dispatch_codec,dispatch_preflight,raster_codec))return false;
        bytes.swap(out);return true;
    }
    const size_t header=43+VGA_DacLogicalRecordSize+RENDER_PaletteRecordSize;
    if(bytes.size()<header+8)return false;
    uint64_t frame_size=0;
    for(unsigned i=0;i<8;++i)frame_size|=uint64_t(static_cast<unsigned char>(bytes[header+i]))<<(8*i);
    if(frame_size>bytes.size()-header-8)return false;
    const size_t phase_header=header+8+size_t(frame_size);
    if(bytes.size()-phase_header<8)return false;
    uint64_t phase_size=0;
    for(unsigned i=0;i<8;++i)phase_size|=uint64_t(static_cast<unsigned char>(bytes[phase_header+i]))<<(8*i);
    if(phase_size>bytes.size()-phase_header-8)return false;
    const size_t mode_at=phase_header+8+size_t(phase_size);
    if(bytes.size()-mode_at<50)return false;
    uint64_t renderer_size=0;
    for(unsigned b=0;b<8;++b)renderer_size|=uint64_t(uint8_t(bytes[mode_at+42+b]))<<(8*b);
    if(renderer_size>bytes.size()-mode_at-50)return false;
    const size_t prefix=mode_at+50+size_t(renderer_size);
    if(bytes.size()<prefix || bytes.compare(0,4,"VJ14"))return false;
    uint64_t size=0;
    for(unsigned i=0;i<8;++i)size|=uint64_t(static_cast<unsigned char>(bytes[4+i]))<<(8*i);
    if(size>bytes.size()-prefix)return false;
    controller=bytes.substr(12,31);
    palette=bytes.substr(43,VGA_DacLogicalRecordSize);
    presentation=bytes.substr(43+VGA_DacLogicalRecordSize,RENDER_PaletteRecordSize);
    frame=bytes.substr(header+8,size_t(frame_size));
    phase=bytes.substr(phase_header+8,size_t(phase_size));
    mode=bytes.substr(mode_at,37);
    dispatch=bytes.substr(mode_at+37,5);
    render_raster=bytes.substr(mode_at+50,size_t(renderer_size));
    memory=bytes.substr(prefix,size_t(size));raster=bytes.substr(prefix+size_t(size));
    if(!raster_codec(render_raster,false,false,mode,phase) || !dispatch_preflight(dispatch,mode) || !mode_codec(mode,false,false) || !phase_codec(phase,false,false) || !frame_codec(frame,false,false) || !palette_preflight(presentation,mode) || !palette_codec(palette,false,false) || !controller_codec(controller,false,false) || !backing(memory,false,false) || !inputs(fonts) ||
       !draw(raster,false,false,fonts))return false;
    if(prepared){
        // Retain the completed framing once. Child codecs still own their
        // native staging; this is not a claim of allocation-free child install.
        std::function<bool()> crtc_stage,dac_stage,frame_stage,dispatch_stage,palette_stage,mode_stage,backing_stage,raster_stage,draw_stage,phase_stage;
        if(prepare_crtc && !prepare_crtc(controller,crtc_stage))return false;
        if(prepare_dac && !prepare_dac(palette,dac_stage))return false;
        if(prepare_frame && !prepare_frame(frame,frame_stage))return false;
        if(prepare_dispatch && !prepare_dispatch(dispatch,dispatch_stage))return false;
        if(prepare_palette && !prepare_palette(presentation,palette_stage))return false;
        if(prepare_mode && !prepare_mode(mode,mode_stage))return false;
        if(prepare_backing && !prepare_backing(memory,backing_stage))return false;
        if(prepare_raster && !prepare_raster(render_raster,mode,phase,raster_stage))return false;
        if(prepare_draw && !prepare_draw(raster,fonts,draw_stage))return false;
        if(prepare_phase && !prepare_phase(phase,phase_stage))return false;
        *prepared=[=]() mutable {
            return (mode_stage?mode_stage():mode_codec(mode,true,false)) && (crtc_stage?crtc_stage():controller_codec(controller,true,false)) && (backing_stage?backing_stage():backing(memory,true,false)) && (dac_stage?dac_stage():palette_codec(palette,true,false)) && (palette_stage?palette_stage():renderer_codec(presentation,true,false)) && (frame_stage?frame_stage():frame_codec(frame,true,false)) && (raster_stage?raster_stage():raster_codec(render_raster,true,false,mode,phase)) && (phase_stage?phase_stage():phase_codec(phase,true,false)) && (dispatch_stage?dispatch_stage():dispatch_codec(dispatch,true,false)) && (draw_stage?draw_stage():draw(raster,true,false,fonts));
        };
        return true;
    }
    if(!install)return true;
    // Every child has preflighted, with saved selector rather than destination
    // latches. Geometry remains a caller-established configuration prerequisite.
    return mode_codec(mode,true,false) && controller_codec(controller,true,false) && backing(memory,true,false) && palette_codec(palette,true,false) && renderer_codec(presentation,true,false) && frame_codec(frame,true,false) && raster_codec(render_raster,true,false,mode,phase) && phase_codec(phase,true,false) && dispatch_codec(dispatch,true,false) && draw(raster,true,false,fonts);
}
#endif
