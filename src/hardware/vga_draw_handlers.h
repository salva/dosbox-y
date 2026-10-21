#ifndef DOSBOX_VGA_DRAW_HANDLERS_H
#define DOSBOX_VGA_DRAW_HANDLERS_H
#include <cstdint>
// Stable native handler identities shared by legacy relocation and strict
// subrecords. Reserved IDs are not defaults; unknown handlers always refuse.
#define VGA_DRAW_HANDLERS(X) \
 X(1,VGA_Draw_1BPP_Line) \
 X(3,VGA_Draw_2BPP_Line) \
 X(4,VGA_Draw_2BPPHiRes_Line) \
 X(5,VGA_Draw_CGA16_Line) \
 X(6,VGA_Draw_4BPP_Line) \
 X(7,VGA_Draw_4BPP_Line_Double) \
 X(8,VGA_Draw_Linear_Line) \
 X(9,VGA_Draw_Xlat32_Linear_Line) \
 X(11,VGA_Draw_VGA_Line_HWMouse) \
 X(12,VGA_Draw_LIN16_Line_HWMouse) \
 X(13,VGA_Draw_LIN32_Line_HWMouse) \
 X(14,VGA_TEXT_Draw_Line) \
 X(15,VGA_TEXT8_Herc_Draw_Line) \
 X(17,VGA_TEXT_Xlat32_Draw_Line) \
 X(18,VGA_Draw_Xlat32_VGA_CRTC_bmode_Line) \
 X(19,VGA_Draw_3270_1BPP_Line) \
 X(20,VGA_Draw_3270_2BPP_Line)
inline bool VGA_DrawHandlerKnown(uint8_t id) {
    switch(id){
#define VGA_KNOWN(id,handler) case id:return true;
    VGA_DRAW_HANDLERS(VGA_KNOWN)
#undef VGA_KNOWN
    default:return false;
    }
}
#endif
