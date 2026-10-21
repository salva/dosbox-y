#ifndef DOSBOX_VGA_SCAN_ADDRESSING_H
#define DOSBOX_VGA_SCAN_ADDRESSING_H
#include "dosbox.h"
#include "vga.h"
// Effect-free native scan addressing arithmetic. Resolved effective inputs,
// not register replay. Caller supplies model identities from dosbox.h/vga.h.
inline Bitu VGA_ResolveScanAddressing(VGAModes mode,MachineType model,SVGACards card,
    bool egavga,bool integrated,Bitu integrated_stride,Bitu scan_len,
    Bitu addr_shift,Bitu blocks) {
	if (integrated) {
		return integrated_stride;
	}

	switch (mode) {
		case M_EGA:
		case M_LIN4:
			return scan_len*(8u<<(unsigned int)addr_shift);
		case M_PACKED4:
			return scan_len*8;
		case M_VGA:
		case M_LIN8:
		case M_LIN15:
		case M_LIN16:
		case M_LIN24:
		case M_LIN32:
			if (mode == M_VGA) {
				if (card == SVGA_TsengET3K || card == SVGA_TsengET4K) {
					/* Observed ET4000AX behavior:
					 *    byte mode OR dword mode scans 256-color 4-pixel groups byte by byte from
					 *    planar RAM. word mode scans every other byte (skips by two).
					 *    We can just scan the buffer normally as linear because of the address
					 *    translation carried out by the ET4000 in chained mode:
					 *
					 *    plane = (addr & 3)   addr = (addr >> 2)
					 *
					 *    TODO: Validate that this is correct. */
					return scan_len*((addr_shift == 1)?16:8);
				}
				else if (model == MCH_MCGA) {
					return blocks*4;
				}
				else {
					/* Most (almost ALL) VGA clones render chained modes as 4 8-bit planes one DWORD apart.
					 * They all act as if writes to chained VGA memory are translated as:
					 * addr = ((addr & ~3) << 2) + (addr & 3) */
					return (unsigned int)scan_len*((unsigned int)(2*4)<<(unsigned int)addr_shift);
				}
			}
			else {
				/* the rest (SVGA modes) can be rendered with sanity */
				if (card == SVGA_TsengET3K || card == SVGA_TsengET4K || card == SVGA_S3Trio) {
					// Real hardware testing (Tseng ET4000) shows that in SVGA modes the
					// standard VGA byte/word/dword mode bits have no effect.
					//
					// This was verified by using TMOTSENG.EXE on real hardware, setting
					// mode 0x2F (640x400 256-color mode) and then playing with the
					// word/dword/byte mode bits.
					//
					// Also noted is that the "count memory clock by 4" bit is set. If
					// you clear it, the hardware acts as if it completes the scanline
					// early and 3/4ths of the screen is the last 4-pixel block repeated.
					//
					// S3 Trio: Testing on a real S3 Virge PCI card shows that the
					//          byte/word/dword bits have no effect on SVGA modes other
					//          than the 16-color 800x600 SVGA mode.
					return scan_len*(2u<<2u);
				}
				else {
					// Other cards (?)
					return scan_len*(2u<<addr_shift);
				}
			}
		case M_PC98:
			return blocks;
		case M_TEXT:
		case M_CGA2:
		case M_CGA16:
		case M_DCGA:
		case M_AMSTRAD: // Next line.
			if (egavga)
				return scan_len*(2u<<addr_shift);
			else
				return blocks;
		case M_CGA4:
			// 2023/04/26: This path M_CGA2 and M_CGA4 is no longer set for EGA/VGA.
			return blocks;
		case M_TANDY2:
			if (model == MCH_MCGA)
				return blocks;
			else
				return blocks/4u;
		case M_TANDY4:
			return blocks;
		case M_TANDY16:
			return blocks;
		case M_TANDY_TEXT:
			return blocks*2;
		case M_HERC_TEXT:
			return blocks*2;
		case M_HERC_GFX:
			return blocks;
		default:
			return blocks*8;
	}

}
#endif
