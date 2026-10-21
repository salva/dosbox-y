#ifndef DOSBOX_VGA_EFFECTIVE_ADDRESSING_H
#define DOSBOX_VGA_EFFECTIVE_ADDRESSING_H
#include "vga_scan_addressing.h"
// Effective source at the last addressing assignment, not current registers.
// Native enum values here are live owner inputs, NOT an archive representation.
enum class VGA_AddressingSource { Initial, Scan, Integrated, TextColumns };
struct VGA_EffectiveAddressing {
    VGA_AddressingSource source=VGA_AddressingSource::Initial;
    VGAModes mode=M_ERROR;
    MachineType model=MCH_VGA;
    SVGACards card=SVGA_None;
    bool egavga=false;
    Bitu stride=0,scan_len=0,addr_shift=0,blocks=0,columns=0;
};
inline Bitu VGA_ReconstructEffectiveAddressing(const VGA_EffectiveAddressing &s) {
    switch(s.source){
    case VGA_AddressingSource::Initial:return 0;
    case VGA_AddressingSource::Integrated:return s.stride;
    case VGA_AddressingSource::TextColumns:return s.columns*2;
    case VGA_AddressingSource::Scan:return VGA_ResolveScanAddressing(s.mode,s.model,s.card,
        s.egavga,false,0,s.scan_len,s.addr_shift,s.blocks);
    }
    return 0; // Internal enum only; archive admission must reject unknown tags.
}
template<class Draw>
void VGA_ApplyEffectiveAddressing(VGA_EffectiveAddressing &effective,Draw &draw,
    const VGA_EffectiveAddressing &next) {
    draw.address_add=VGA_ReconstructEffectiveAddressing(next);
    effective=next;
}
inline VGA_EffectiveAddressing VGA_ScanAddressingInputs(VGAModes mode,MachineType model,
    SVGACards card,bool egavga,bool integrated,Bitu stride,Bitu scan_len,Bitu shift,Bitu blocks) {
    VGA_EffectiveAddressing next;
    if(integrated){next.source=VGA_AddressingSource::Integrated;next.stride=stride;}
    else {next.source=VGA_AddressingSource::Scan;next.mode=mode;next.model=model;
        next.card=card;next.egavga=egavga;next.scan_len=scan_len;next.addr_shift=shift;next.blocks=blocks;}
    return next;
}
#endif
