#ifndef DOSBOX_VGA_EVENT_STATE_H
#define DOSBOX_VGA_EVENT_STATE_H
#include "vga_epoch.h"
#include "vga_draw_progress.h"
// One staged commit for the demonstrated vertical-event dependency. This remains
// an unchanged-configuration subrecord, not the complete VGA device payload.
template<class Draw>
bool VGA_EventStateRecord(std::string &bytes,bool install,bool encode,
                          Draw &draw,double &fps,double &base,int &frames) {
    std::string epoch,progress;
    if(encode) {
        if(!VGA_EpochRecord(epoch,false,true,fps,base,frames) ||
           !VGA_DrawProgressRecord(progress,false,true,draw))return false;
        std::string out="VT01";
        out+=epoch;out+=progress;
        bytes.swap(out);return true;
    }
    // VE01 has a fixed, versioned length; VD02 enforces its exact own length.
    if(bytes.size()<28 || bytes.compare(0,4,"VT01")!=0)return false;
    epoch=bytes.substr(4,24);progress=bytes.substr(28);
    double next_fps=fps,next_base=base;int next_frames=frames;
    if(!VGA_EpochRecord(epoch,true,false,next_fps,next_base,next_frames) ||
       !VGA_DrawProgressRecord(progress,false,false,draw))return false;
    if(!install)return true;
    // Both records have passed full preflight. Progress installation is staged
    // itself and is the only remaining fallible operation before scalar commit.
    if(!VGA_DrawProgressRecord(progress,true,false,draw))return false;
    fps=next_fps;base=next_base;frames=next_frames;
    return true;
}
#endif
