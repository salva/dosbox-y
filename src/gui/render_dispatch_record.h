/* GPL-2.0-or-later. Common renderer continuation phase, not native dispatch. */
#ifndef DOSBOX_RENDER_DISPATCH_RECORD_H
#define DOSBOX_RENDER_DISPATCH_RECORD_H
#include <string>
#include <stdint.h>
// These distinguish future consumption: lazy comparison, source-only finishing,
// scaling, forced cache refresh and pending palette consumption cannot be derived
// solely from row counters (the same row can be reached through each branch).
enum class RenderContinuation : uint8_t {
    Idle, LazyCompare, SourceOnly, Scale, Refresh, Palette,
    FullLine, FullLineWait // unsupported release configuration, never encoded
};
inline bool RENDER_DispatchRecord(std::string &bytes,bool install,bool encode,
                                 RenderContinuation &phase) {
    if(encode){
        if(unsigned(phase)>unsigned(RenderContinuation::Palette))return false;
        std::string out="RH03";out.push_back(char(phase));bytes.swap(out);return true;
    }
    if(bytes.size()!=5 || bytes.compare(0,4,"RH03"))return false;
    const unsigned value=static_cast<unsigned char>(bytes[4]);
    if(value>unsigned(RenderContinuation::Palette))return false;
    if(install)phase=static_cast<RenderContinuation>(value);
    return true;
}
#endif
