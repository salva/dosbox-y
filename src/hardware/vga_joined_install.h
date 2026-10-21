#ifndef DOSBOX_VGA_JOINED_INSTALL_H
#define DOSBOX_VGA_JOINED_INSTALL_H
#include <string>
#include "vga_aperture_context.h"
// Complete logical child admission precedes mutation. Mapping must see installed
// source registers/configuration, not destination latches. Any false result
// after logical installation requires caller-owned fatal disposal (no rollback).
// No guest ticks, setup/register replay, or drawing acquisition here.
template<class Logical,class Mapping,class Invalidate>
bool VGA_InstallJoinedVideoMemory(std::string &bytes,
    const VGA_ApertureContext &source,Logical logical,Mapping mapping,
    Invalidate invalidate) {
    if(!logical(bytes,false,false))return false;
    if(!logical(bytes,true,false))return false;
    if(!mapping(source,false) || !mapping(source,true))return false;
    invalidate();
    return true;
}
#endif
