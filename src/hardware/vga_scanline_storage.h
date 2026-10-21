#ifndef DOSBOX_VGA_SCANLINE_STORAGE_H
#define DOSBOX_VGA_SCANLINE_STORAGE_H
#include <limits>
// Common renderer's logical source width owns scanline geometry. The margin
// covers panning and temporary text input; native allocation size is derived.
inline bool VGA_ScanlineStorageSize(unsigned width,unsigned &bytes) {
    if(width>(std::numeric_limits<unsigned>::max()-1024u)/4u)return false;
    bytes=width*4u+1024u;return true;
}
#endif
