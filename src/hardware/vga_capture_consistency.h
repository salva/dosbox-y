#ifndef DOSBOX_VGA_CAPTURE_CONSISTENCY_H
#define DOSBOX_VGA_CAPTURE_CONSISTENCY_H
#include <string>
#include <cstdint>
#include "vga_dac_logical_record.h"
#include "../gui/render_palette_record.h"
// Render no longer carries duplicate renderer/device payload. Vga's complete
// codec validates all composed children; the other record names its sole owner.
inline bool VGA_CapturedVideoConsistent(const std::string &video,const std::string &render) {
    return video.size()>=12 && video.compare(0,4,"VJ14")==0 &&
           render=="RB01Vga/VJ14";
}
#endif
