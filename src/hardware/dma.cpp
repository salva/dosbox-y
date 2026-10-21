#include <array>
#include <functional>
#include <vector>
#include <utility>
/*
 *  Copyright (C) 2002-2021  The DOSBox Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#include <assert.h>
#include <vector>
#include <string.h>
#include "dosbox.h"
#include "logging.h"
#include "mem.h"
#include "inout.h"
#include "dma.h"
#include "pic.h"
#include "paging.h"
#include "setup.h"
#include "control.h"

#ifdef _MSC_VER
# define MIN(a,b) ((a) < (b) ? (a) : (b))
# define MAX(a,b) ((a) > (b) ? (a) : (b))
#else
# define MIN(a,b) std::min(a,b)
# define MAX(a,b) std::max(a,b)
#endif

const char *DMAActorStr(const DMAActor a) {
	switch (a) {
		case DMAA_NONE: return "none";
		case DMAA_CONTROLLER: return "DMA controller";
		case DMAA_GUEST: return "DOS guest";
		case DMAA_REISSUE: return "reissue";
		default: break;
	}

	return "?";
}

bool has_pcibus_enable(void);

DmaController *DmaControllers[2]={NULL};
unsigned char dma_extra_page_registers[16]={0}; /* 0x80-0x8F */
bool enable_dma_extra_page_registers = true;
bool dma_page_register_writeonly = false;

#define EMM_PAGEFRAME4K	((0xE000*16)/4096)
uint32_t ems_board_mapping[LINK_START];

static uint32_t dma_wrapping = 0xffff;

bool enable_1st_dma = true;
bool enable_2nd_dma = true;
bool allow_decrement_mode = true;
int isadma128k = -1;

static void UpdateEMSMapping(void) {
	/* if EMS is not present, this will result in a 1:1 mapping */
	Bitu i;
	for (i=0;i<0x10;i++) {
		ems_board_mapping[EMM_PAGEFRAME4K+i]=paging.firstmb[EMM_PAGEFRAME4K+i];
	}
}

enum {
    DMA_INCREMENT,
    DMA_DECREMENT
};

/* DMA block anti-copypasta common code */
template <const unsigned int dma_mode> static inline void DMA_BlockReadCommonSetup(
    /*output*/PhysPt &o_xfer,unsigned int &o_size,
     /*input*/PhysPt const spage,PhysPt offset,Bitu size,const uint8_t dma16,const uint32_t DMA16_ADDRMASK) {
    assert(size != 0u);

	const Bitu highpart_addr_page = spage>>12;
	size <<= dma16;
	offset <<= dma16;
	const uint32_t dma_wrap = (((0xfffful << dma16) + dma16)&DMA16_ADDRMASK) | dma_wrapping;
    offset &= dma_wrap;
    Bitu page = highpart_addr_page+(offset >> 12); /* page */
    offset &= 0xFFFu; /* 4KB offset in page */
    /* care for EMS pageframe etc. */
    if (page < EMM_PAGEFRAME4K) page = paging.firstmb[page];
    else if (page < EMM_PAGEFRAME4K+0x10) page = ems_board_mapping[page];
    else if (page < LINK_START) page = paging.firstmb[page];
    /* check our work, should not cross 4KB, then transfer linearly. Do not remove {} curly braces, assert() may compile to nothing. */
    if (dma_mode == DMA_INCREMENT)
        { assert((offset + size - ((Bitu)1u << dma16)) < 4096); } /* should stop with offset at or before first byte of next page */
    else if (dma_mode == DMA_DECREMENT)
        { assert(offset >= (size - ((Bitu)1u << dma16))); } /* should stop with offset at or after the last byte of the previous page */
    /* result */
    o_xfer = (PhysPt)((page * 4096u) + offset);
    o_size = (unsigned int)size;
}

/* read a block from physical memory.
 * This code assumes new DMA read code that transfers 4KB at a time (4KB byte or 2KB word) therefore it is safe
 * to compute the page and offset once and transfer in a tight loop. */
template <const unsigned int dma_mode> static void DMA_BlockRead4KB(const PhysPt spage,const PhysPt offset,void * data,const Bitu size,const uint8_t dma16,const uint32_t DMA16_ADDRMASK) {
	uint8_t *write = (uint8_t*)data;
    unsigned int o_size;
    PhysPt xfer;

    DMA_BlockReadCommonSetup<dma_mode>(/*&*/xfer,/*&*/o_size,spage,offset,size,dma16,DMA16_ADDRMASK);
    if (!dma16) { // 8-bit
        for ( ; o_size ; o_size--, (dma_mode == DMA_DECREMENT ? (xfer--) : (xfer++)) ) *write++ = phys_readb(xfer);
    }
    else { // 16-bit
        assert((o_size & 1u) == 0);
        assert((xfer   & 1u) == 0);
        for ( ; o_size ; o_size -= 2, (dma_mode == DMA_DECREMENT ? (xfer -= 2) : (xfer += 2)), write += 2 ) host_writew(write,phys_readw(xfer));
    }
}

/* write a block into physical memory.
 * assume caller has already clipped the transfer to stay within a 4KB page. */
template <const unsigned int dma_mode> static void DMA_BlockWrite4KB(PhysPt spage,PhysPt offset,const void * data,Bitu size,uint8_t dma16,const uint32_t DMA16_ADDRMASK) {
    const uint8_t *read = (const uint8_t*)data;
    unsigned int o_size;
    PhysPt xfer;

    DMA_BlockReadCommonSetup<dma_mode>(/*&*/xfer,/*&*/o_size,spage,offset,size,dma16,DMA16_ADDRMASK);
    if (!dma16) { // 8-bit
        for ( ; o_size ; o_size--, (dma_mode == DMA_DECREMENT ? (xfer--) : (xfer++)) ) phys_writeb(xfer,*read++);
    }
    else { // 16-bit
        assert((o_size & 1u) == 0);
        assert((xfer   & 1u) == 0);
        for ( ; o_size ; o_size -= 2, (dma_mode == DMA_DECREMENT ? (xfer -= 2) : (xfer += 2)), read += 2 ) phys_writew(xfer,host_readw(read));
    }
}

DmaChannel * GetDMAChannel(uint8_t chan) {
	if (chan<4) {
		/* channel on first DMA controller */
		if (DmaControllers[0]) return DmaControllers[0]->GetChannel(chan);
	} else if (chan<8) {
		/* channel on second DMA controller */
		if (DmaControllers[1]) return DmaControllers[1]->GetChannel(chan-4);
	}
	return NULL;
}

/* remove the second DMA controller (ports are removed automatically) */
void CloseSecondDMAController(void) {
	if (DmaControllers[1]) {
		delete DmaControllers[1];
		DmaControllers[1]=NULL;
	}
}

/* check availability of second DMA controller, needed for SB16 */
bool SecondDMAControllerAvailable(void) {
	if (DmaControllers[1]) return true;
	else return false;
}

static uint8_t pc98_port_29h = 0;

static void DMA_Write_Port(Bitu port,Bitu val,Bitu /*iolen*/) {
    if (IS_PC98_ARCH) {
        // I/O port translation
        if (port < 0x20u)
            port >>= 1u;
        else if (port < 0x28) {/* "bank" registers at 21h, 23h, 25h, 27h */
            switch ((port>>1u)&3u) {
                case 0:/* 21h DMA channel 1 */  port=0x83; break;
                case 1:/* 23h DMA channel 2 */  port=0x81; break;
                case 2:/* 25h DMA channel 3 */  port=0x82; break;
                case 3:/* 27h DMA channel 0 */  port=0x87; break;
                default: abort(); break;
            }
        }
        else if (port == 0x29) { /* auto bank increment */
            pc98_port_29h = (uint8_t)val;
            DmaControllers[0]->GetChannel(val & 3)->page_bank_increment_wraparound =
                ((val & 0x08) ? 0xF0 : 0x00) +
                ((val & 0x04) ? 0x0F : 0x00);
#if 0
            LOG_MSG("DMA channel %u page auto increment mask %x",
                (unsigned int)(val&3u),
                DmaControllers[0]->GetChannel(val & 3)->page_bank_increment_wraparound);
#endif
        }
        else {
            abort();
        }
    }

	if (port<0x10) {
		/* write to the first DMA controller (channels 0-3) */
		DmaControllers[0]->WriteControllerReg(port,val,1);
	} else if (port>=0xc0 && port <=0xdf) {
		/* write to the second DMA controller (channels 4-7) */
		DmaControllers[1]->WriteControllerReg((port-0xc0) >> 1,val,1);
	} else {
		UpdateEMSMapping();
		dma_extra_page_registers[port&0xF] = (unsigned char)val;
		switch (port) {
			/* write DMA page register */
			case 0x81:GetDMAChannel(2)->SetPage((uint8_t)val);break;
			case 0x82:GetDMAChannel(3)->SetPage((uint8_t)val);break;
			case 0x83:GetDMAChannel(1)->SetPage((uint8_t)val);break;
			case 0x87:GetDMAChannel(0)->SetPage((uint8_t)val);break;
			case 0x89:GetDMAChannel(6)->SetPage((uint8_t)val);break;
			case 0x8a:GetDMAChannel(7)->SetPage((uint8_t)val);break;
			case 0x8b:GetDMAChannel(5)->SetPage((uint8_t)val);break;
			case 0x8f:GetDMAChannel(4)->SetPage((uint8_t)val);break;
			default:
				  if (!enable_dma_extra_page_registers)
					  LOG(LOG_DMACONTROL,LOG_NORMAL)("Trying to write undefined DMA page register %x",(int)port);
				  break;
		}
	}
}

static Bitu DMA_Read_Port(Bitu port,Bitu iolen) {
    if (IS_PC98_ARCH) {
        // I/O port translation
        if (port < 0x20u)
            port >>= 1u;
        else if (port < 0x28) {/* "bank" registers at 21h, 23h, 25h, 27h */
            switch ((port>>1u)&3u) {
                case 0:/* 21h DMA channel 1 */  port=0x83; break;
                case 1:/* 23h DMA channel 2 */  port=0x81; break;
                case 2:/* 25h DMA channel 3 */  port=0x82; break;
                case 3:/* 27h DMA channel 0 */  port=0x87; break;
                default: abort(); break;
            }
        }
        else if (port == 0x29) { /* auto bank increment */
            return pc98_port_29h;
        }
        else {
            abort();
        }
    }

	if (port<0x10) {
		/* read from the first DMA controller (channels 0-3) */
		return DmaControllers[0]->ReadControllerReg(port,iolen);
	} else if (port>=0xc0 && port <=0xdf) {
		/* read from the second DMA controller (channels 4-7) */
		return DmaControllers[1]->ReadControllerReg((port-0xc0) >> 1,iolen);
	} else {
		/* if we're emulating PC/XT DMA controller behavior, then the page registers
		 * are write-only and cannot be read */
		if (dma_page_register_writeonly)
			return ~0UL;

		switch (port) {
			/* read DMA page register */
			case 0x81:return GetDMAChannel(2)->pagenum;
			case 0x82:return GetDMAChannel(3)->pagenum;
			case 0x83:return GetDMAChannel(1)->pagenum;
			case 0x87:return GetDMAChannel(0)->pagenum;
			case 0x89:return GetDMAChannel(6)->pagenum;
			case 0x8a:return GetDMAChannel(7)->pagenum;
			case 0x8b:return GetDMAChannel(5)->pagenum;
			case 0x8f:return GetDMAChannel(4)->pagenum;
			default:
				  if (enable_dma_extra_page_registers)
					return dma_extra_page_registers[port&0xF];
 
				  LOG(LOG_DMACONTROL,LOG_NORMAL)("Trying to read undefined DMA page register %x",(int)port);
				  break;
		}
	}

	return ~0UL;
}

void DmaController::WriteControllerReg(Bitu reg,Bitu val,Bitu /*len*/) {
	DmaChannel * chan;
	switch (reg) {
	/* set base address of DMA transfer (1st byte low part, 2nd byte high part) */
	case 0x0:case 0x2:case 0x4:case 0x6:
		UpdateEMSMapping();
		chan=GetChannel((uint8_t)(reg >> 1));
		flipflop=!flipflop;
		if (flipflop) {
			chan->baseaddr=(uint16_t)((chan->baseaddr&0xff00)|val);
			chan->curraddr=(uint32_t)((chan->curraddr&0xff00)|val);
		} else {
			chan->baseaddr=(uint16_t)((chan->baseaddr&0x00ff)|(val << 8));
			chan->curraddr=(uint32_t)((chan->curraddr&0x00ff)|(val << 8));
		}
		break;
	/* set DMA transfer count (1st byte low part, 2nd byte high part) */
	case 0x1:case 0x3:case 0x5:case 0x7:
		UpdateEMSMapping();
		chan=GetChannel((uint8_t)(reg >> 1));
		flipflop=!flipflop;
		if (flipflop) {
			chan->basecnt=(uint16_t)((chan->basecnt&0xff00)|val);
			chan->currcnt=(uint16_t)((chan->currcnt&0xff00)|val);
		} else {
			chan->basecnt=(uint16_t)((chan->basecnt&0x00ff)|(val << 8));
			chan->currcnt=(uint16_t)((chan->currcnt&0x00ff)|(val << 8));
		}
		break;
	case 0x8:		/* Command reg not used */
		break;
	case 0x9:		/* Request registers, memory to memory */
		//TODO Warning?
		break;
	case 0xa:		/* Mask Register */
		if ((val & 0x4)==0) UpdateEMSMapping();
		chan=GetChannel(val & 3);
		chan->masked_by = DMAA_GUEST;
		chan->SetMask((val & 0x4)>0);
		break;
	case 0xb:		/* Mode Register */
		UpdateEMSMapping();
		chan=GetChannel(val & 3);
		chan->autoinit=(val & 0x10) > 0;
		chan->increment=(!allow_decrement_mode) || ((val & 0x20) == 0); /* 0=increment 1=decrement */
        chan->transfer_mode=((val >> 2) & 3);
		//TODO Maybe other bits? Like bits 6-7 to select demand/single/block/cascade mode? */
		break;
	case 0xc:		/* Clear Flip/Flip */
		flipflop=false;
		break;
	case 0xd:		/* Master Clear/Reset */
		for (uint8_t ct=0;ct<4;ct++) {
			chan=GetChannel(ct);
			chan->masked_by = DMAA_GUEST;
			chan->SetMask(true);
			chan->tcount=false;
		}
		flipflop=false;
		break;
	case 0xe:		/* Clear Mask register */		
		UpdateEMSMapping();
		for (uint8_t ct=0;ct<4;ct++) {
			chan=GetChannel(ct);
			chan->masked_by = DMAA_GUEST;
			chan->SetMask(false);
		}
		break;
	case 0xf:		/* Multiple Mask register */
		UpdateEMSMapping();
		for (uint8_t ct=0;ct<4;ct++) {
			chan=GetChannel(ct);
			chan->masked_by = DMAA_GUEST;
			chan->SetMask(val & 1);
			val>>=1;
		}
		break;
	}
}

Bitu DmaController::ReadControllerReg(Bitu reg,Bitu /*len*/) {
	DmaChannel * chan;Bitu ret;
	switch (reg) {
	/* read base address of DMA transfer (1st byte low part, 2nd byte high part) */
	case 0x0:case 0x2:case 0x4:case 0x6:
		chan=GetChannel((uint8_t)(reg >> 1));
		chan->DoCallBack(DMA_READ_COUNTER);
		flipflop=!flipflop;
		if (flipflop) {
			return chan->curraddr & 0xff;
		} else {
			return (chan->curraddr >> 8) & 0xff;
		}
	/* read DMA transfer count (1st byte low part, 2nd byte high part) */
	case 0x1:case 0x3:case 0x5:case 0x7:
		chan=GetChannel((uint8_t)(reg >> 1));
		chan->DoCallBack(DMA_READ_COUNTER);
		flipflop=!flipflop;
		if (flipflop) {
			return chan->currcnt & 0xff;
		} else {
			return (chan->currcnt >> 8) & 0xff;
		}
	case 0x8:		/* Status Register */
		ret=0;
		for (uint8_t ct=0;ct<4;ct++) {
			chan=GetChannel(ct);
			chan->DoCallBack(DMA_READ_COUNTER);
			if (chan->tcount) ret |= (Bitu)1U << ct;
			chan->tcount=false;
			if (chan->request) ret |= (Bitu)1U << (4U + ct);
		}
		return ret;
	case 0xc:		/* Clear Flip/Flip (apparently most motherboards will treat read OR write as reset) */
		flipflop=false;
		break;
	case 0xf:		/* Multiple Mask register, undocumented read back */
		ret=0;
		for (uint8_t ct=0;ct<4;ct++) {
			chan=GetChannel(ct);
			if (chan->masked) ret |= 1u << ct;
		}
		return ret;
	default:
		LOG(LOG_DMACONTROL,LOG_NORMAL)("Trying to read undefined DMA port %x",(int)reg);
		break;
	}
	return 0xffffffff;
}

DmaChannel::DmaChannel(uint8_t num, bool dma16) {
	masked = true;
	masked_by = DMAA_CONTROLLER;
	callback = NULL;
	channum = num;
	DMA16 = dma16 ? 0x1 : 0x0;
	transfer_mode = 0;

	if (isadma128k >= 0)
		Set128KMode(isadma128k > 0); // user's choice
	else
		Set128KMode(true); // most hardware seems to implement the 128K case

	LOG(LOG_DMACONTROL,LOG_DEBUG)("DMA channel %u. DMA16_PAGESHIFT=%u DMA16_ADDRMASK=0x%lx",
			(unsigned int)channum,(unsigned int)DMA16_PAGESHIFT,(unsigned long)DMA16_ADDRMASK);
	pagenum = 0;
	pagebase = 0;
	baseaddr = 0;
	curraddr = 0;
	basecnt = 0;
	currcnt = 0;
	increment = true;
	autoinit = false;
	tcount = false;
	request = false;
}

Bitu DmaChannel::Read(Bitu want, uint8_t * buffer) {
	Bitu done=0;
	curraddr &= dma_wrapping;

	/* ISA devices cannot cycle DMA if the controller has masked the channel! Fix your code! */
	if (masked) {
		LOG(LOG_DMACONTROL,LOG_WARN)("BUG: Attempted DMA channel read while channel masked");
		return 0;
	}
    /* You cannot read a DMA channel configured for writing (to memory) */
    if (transfer_mode != DMAT_READ) {
        LOG(LOG_DMACONTROL,LOG_WARN)("BUG: Attempted DMA channel read when DMA channel is configured by guest for writing (to memory)");
        std::string psp_name;
        DOS_MCB psp_mcb(dos.psp()-1);
        psp_name = psp_mcb.GetFileName();
        if (psp_name != "DIAGNOSE") // Wengier: Hack for Creative DIAGNOSE.EXE tool for now until the DMA recording function is implemented
            return 0;
    }

    /* WARNING: "want" is expressed in DMA transfer units.
     *          For 8-bit DMA, want is in bytes.
     *          For 16-bit DMA, want is in 16-bit WORDs.
     *          Keep that in mind when writing code to call this function!
     *          Perhaps a future modification could provide an alternate
     *          Read function that expresses the count in bytes so the caller
     *          cannot accidentally cause buffer overrun issues that cause
     *          mystery crashes. */

    const uint32_t addrmask = 0xFFFu >> DMA16; /* 16-bit ISA style DMA needs 0x7FFF, else 0xFFFF. Use 0x7FF/0xFFF (4KB) for simplicity reasons. */
    while (want > 0) {
        const uint32_t addr =
            curraddr & addrmask;
        const Bitu wrapdo =
            increment ?
                /*inc*/((addrmask + 1u) - addr) :   /* how many transfer units until (end of 4KB page) + 1 */
                /*dec*/(addr + 1u);                 /* how many transfer units until (start of 4KB page) - 1 */
        const Bitu cando =
            MIN(MIN(want,Bitu(currcnt+1u)),wrapdo);
        assert(wrapdo != (Bitu)0);
        assert(cando != (Bitu)0);
        assert(cando <= want);
        assert(cando <= (addrmask + 1u));

        if (increment) {
            assert((curraddr & (~addrmask)) == ((curraddr + ((uint32_t)cando - 1u)) & (~addrmask)));//check our work, must not cross a 4KB boundary
            DMA_BlockRead4KB<DMA_INCREMENT>(pagebase,curraddr,buffer,cando,DMA16,DMA16_ADDRMASK);
            curraddr += (uint32_t)cando;
        }
        else {
            assert((curraddr & (~addrmask)) == ((curraddr - ((uint32_t)cando - 1u)) & (~addrmask)));//check our work, must not cross a 4KB boundary
            DMA_BlockRead4KB<DMA_DECREMENT>(pagebase,curraddr,buffer,cando,DMA16,DMA16_ADDRMASK);
            curraddr -= (uint32_t)cando;
        }

        curraddr &= dma_wrapping;
        buffer += cando << DMA16;
        currcnt -= (uint16_t)cando;
        want -= cando;
        done += cando;

        if (IS_PC98_ARCH) {
            /* check wraparound, to emulate auto bank increment.
             * do not check DMA16 because PC-98 does not have 16-bit DMA channels.
             *
             * The PC-98 port of Sim City 2000 needs this to properly play digitized speech,
             * especially "reticulating splines". */
            if ((( increment) && (curraddr & 0xFFFFu) == 0u) ||
                ((!increment) && (curraddr & 0xFFFFu) == 0xFFFFu)) {
                page_bank_increment();
            }
        }

        if (currcnt == 0xFFFF) {
            ReachedTC();
            if (autoinit) {
                currcnt = basecnt;
                curraddr = baseaddr;
                UpdateEMSMapping();
            } else {
                /* NTS: This is what the 8237 actually does: Sets TC and sets the mask bit of the channel.
                 *
                 *      "8237A
                 *      Table 1. Pin Description (Continued)
                 *      Symbol Type Name and Function
                 *      EOP I/O END OF PROCESS: End of Process is an active low bidirectional
                 *      signal. Information concerning the completion of DMA services is
                 *      available at the bidirectional EOP pin. The 8237A allows an
                 *      external signal to terminate an active DMA service. This is
                 *      accomplished by pulling the EOP input low with an external EOP
                 *      signal. The 8237A also generates a pulse when the terminal count
                 *      (TC) for any channel is reached. This generates an EOP signal
                 *      which is output through the EOP line. The reception of EOP, either
                 *      internal or external, will cause the 8237A to terminate the service,
                 *      reset the request, and, if Autoinitialize is enabled, to write the base
                 *      registers to the current registers of that channel. The mask bit and
                 *      TC bit in the status word will be set for the currently active channel
                 *      by EOP unless the channel is programmed for Autoinitialize. In that
                 *      case, the mask bit remains unchanged. During memory-to-memory
                 *      transfers, EOP will be output when the TC for channel 1 occurs.
                 *      EOP should be tied high with a pull-up resistor if it is not used to
                 *      prevent erroneous end of process inputs."
                 *
                 *      [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/DMA%20controller/8237/8237A%20HIGH%20PERFORMANCE%20PROGRAMMABLE%20DMA%20CONTROLLER%20%288237A%2d5%29%20%281993%2d09%29%2epdf]
                 */
                masked = true;
                masked_by = DMAA_CONTROLLER;
                UpdateEMSMapping();
                DoCallBack(DMA_MASKED);
                break;
            }
        }
    }

	return done;
}

Bitu DmaChannel::Write(Bitu want, uint8_t * buffer) {
	Bitu done=0;
	curraddr &= dma_wrapping;

	/* ISA devices cannot cycle DMA if the controller has masked the channel! Fix your code! */
	if (masked) {
		LOG(LOG_DMACONTROL,LOG_WARN)("BUG: Attempted DMA channel write while channel masked");
		return 0;
	}
    /* You cannot write a DMA channel configured for reading (from memory) */
    if (transfer_mode != DMAT_WRITE) {
        LOG(LOG_DMACONTROL,LOG_WARN)("BUG: Attempted DMA channel write when DMA channel is configured by guest for reading (from memory)");
        return 0;
    }

    /* WARNING: "want" is expressed in DMA transfer units.
     *          For 8-bit DMA, want is in bytes.
     *          For 16-bit DMA, want is in 16-bit WORDs.
     *          Keep that in mind when writing code to call this function!
     *          Perhaps a future modification could provide an alternate
     *          Read function that expresses the count in bytes so the caller
     *          cannot accidentally cause buffer overrun issues that cause
     *          mystery crashes. */

    const uint32_t addrmask = 0xFFFu >> DMA16; /* 16-bit ISA style DMA needs 0x7FFF, else 0xFFFF. Use 0x7FF/0xFFF (4KB) for simplicity reasons. */
    while (want > 0) {
        const uint32_t addr =
            curraddr & addrmask;
        const Bitu wrapdo =
            increment ?
                /*inc*/((addrmask + 1u) - addr) :   /* how many transfer units until (end of 4KB page) + 1 */
                /*dec*/(addr + 1u);                 /* how many transfer units until (start of 4KB page) - 1 */
        const Bitu cando =
            MIN(MIN(want,Bitu(currcnt+1u)),wrapdo);
        assert(wrapdo != (Bitu)0);
        assert(cando != (Bitu)0);
        assert(cando <= want);
        assert(cando <= (addrmask + 1u));

        if (increment) {
            assert((curraddr & (~addrmask)) == ((curraddr + ((uint32_t)cando - 1u)) & (~addrmask)));//check our work, must not cross a 4KB boundary
            DMA_BlockWrite4KB<DMA_INCREMENT>(pagebase,curraddr,buffer,cando,DMA16,DMA16_ADDRMASK);
            curraddr += (uint32_t)cando;
        }
        else {
            assert((curraddr & (~addrmask)) == ((curraddr - ((uint32_t)cando - 1u)) & (~addrmask)));//check our work, must not cross a 4KB boundary
            DMA_BlockWrite4KB<DMA_DECREMENT>(pagebase,curraddr,buffer,cando,DMA16,DMA16_ADDRMASK);
            curraddr -= (uint32_t)cando;
        }

        curraddr &= dma_wrapping;
        buffer += cando << DMA16;
        currcnt -= (uint16_t)cando;
        want -= cando;
        done += cando;

        if (IS_PC98_ARCH) {
            /* check wraparound, to emulate auto bank increment.
             * do not check DMA16 because PC-98 does not have 16-bit DMA channels.
             *
             * The PC-98 port of Sim City 2000 needs this to properly play digitized speech,
             * especially "reticulating splines". */
            if ((( increment) && (curraddr & 0xFFFFu) == 0u) ||
                ((!increment) && (curraddr & 0xFFFFu) == 0xFFFFu)) {
                page_bank_increment();
            }
        }

        if (currcnt == 0xFFFF) {
            ReachedTC();
            if (autoinit) {
                currcnt = basecnt;
                curraddr = baseaddr;
                UpdateEMSMapping();
            } else {
                /* NTS: This is what the 8237 actually does: Sets TC and sets the mask bit of the channel.
                 *
                 *      "8237A
                 *      Table 1. Pin Description (Continued)
                 *      Symbol Type Name and Function
                 *      EOP I/O END OF PROCESS: End of Process is an active low bidirectional
                 *      signal. Information concerning the completion of DMA services is
                 *      available at the bidirectional EOP pin. The 8237A allows an
                 *      external signal to terminate an active DMA service. This is
                 *      accomplished by pulling the EOP input low with an external EOP
                 *      signal. The 8237A also generates a pulse when the terminal count
                 *      (TC) for any channel is reached. This generates an EOP signal
                 *      which is output through the EOP line. The reception of EOP, either
                 *      internal or external, will cause the 8237A to terminate the service,
                 *      reset the request, and, if Autoinitialize is enabled, to write the base
                 *      registers to the current registers of that channel. The mask bit and
                 *      TC bit in the status word will be set for the currently active channel
                 *      by EOP unless the channel is programmed for Autoinitialize. In that
                 *      case, the mask bit remains unchanged. During memory-to-memory
                 *      transfers, EOP will be output when the TC for channel 1 occurs.
                 *      EOP should be tied high with a pull-up resistor if it is not used to
                 *      prevent erroneous end of process inputs."
                 *
                 *      [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/DMA%20controller/8237/8237A%20HIGH%20PERFORMANCE%20PROGRAMMABLE%20DMA%20CONTROLLER%20%288237A%2d5%29%20%281993%2d09%29%2epdf]
                 */
                masked = true;
                masked_by = DMAA_CONTROLLER;
                UpdateEMSMapping();
                DoCallBack(DMA_MASKED);
                break;
            }
        }
    }

	return done;
}

void DMA_SetWrapping(uint32_t wrap) {
	dma_wrapping = wrap;
}

void DMA_FreeControllers() {
	if (DmaControllers[0]) {
		delete DmaControllers[0];
		DmaControllers[0]=NULL;
	}
	if (DmaControllers[1]) {
		delete DmaControllers[1];
		DmaControllers[1]=NULL;
	}
}

void DMA_Destroy(Section* /*sec*/) {
	DMA_FreeControllers();
}

// Shared reset-time installer; route ownership remains in controller IO handles.
static void DMA_InstallControllerRoutes() {

	for (uint16_t i=0;i<0x10;i++) {
		Bitu mask = IO_MB;
		if (i < 8) mask |= IO_MW;

		if (enable_1st_dma) {
			/* install handler for first DMA controller ports */
			DmaControllers[0]->DMA_WriteHandler[i].Install(IS_PC98_ARCH ? ((i * 2u) + 1u) : i,DMA_Write_Port,mask);
			DmaControllers[0]->DMA_ReadHandler[i].Install(IS_PC98_ARCH ? ((i * 2u) + 1u) : i,DMA_Read_Port,mask);
		}
		if (enable_2nd_dma) {
            assert(!IS_PC98_ARCH);
			/* install handler for second DMA controller ports */
			DmaControllers[1]->DMA_WriteHandler[i].Install(0xc0u+i*2u,DMA_Write_Port,mask);
			DmaControllers[1]->DMA_ReadHandler[i].Install(0xc0u+i*2u,DMA_Read_Port,mask);
		}
	}

	if (enable_1st_dma) {
        if (IS_PC98_ARCH) {
            /* install handlers for ports 0x21-0x29 odd */
            for (uint16_t i=0;i < 5;i++) {
                DmaControllers[0]->DMA_WriteHandler[0x10+i].Install(0x21+(i*2u),DMA_Write_Port,IO_MB,1);
                DmaControllers[0]->DMA_ReadHandler[0x10+i].Install(0x21+(i*2u),DMA_Read_Port,IO_MB,1);
            }
        }
        else {
            /* install handlers for ports 0x81-0x83 (on the first DMA controller) */
            DmaControllers[0]->DMA_WriteHandler[0x10].Install(0x80,DMA_Write_Port,IO_MB,8);
            DmaControllers[0]->DMA_ReadHandler[0x10].Install(0x80,DMA_Read_Port,IO_MB,8);
        }
	}

	if (enable_2nd_dma) {
        assert(!IS_PC98_ARCH);
        /* install handlers for ports 0x81-0x83 (on the second DMA controller) */
		DmaControllers[1]->DMA_WriteHandler[0x10].Install(0x88,DMA_Write_Port,IO_MB,8);
		DmaControllers[1]->DMA_ReadHandler[0x10].Install(0x88,DMA_Read_Port,IO_MB,8);
	}

}

// Check the actual dispatch inventory without repairing or reinstalling it.
// Scoped IBM routes only: PC98 requires its separate bank-register contract.
static bool DMA_FileRoutesValid() {
    if(IS_PC98_ARCH||machine==MCH_PCJR)return false;
    if(bool(DmaControllers[0])!=enable_1st_dma||
       bool(DmaControllers[1])!=enable_2nd_dma)return false;
    for(unsigned i=0;i<2;++i){
        if(!DmaControllers[i])continue;
        for(unsigned j=0;j<16;++j){
            const unsigned port=i?0xc0+j*2:j;
            if(io_readhandlers[0][port]!=DMA_Read_Port||
               io_writehandlers[0][port]!=DMA_Write_Port)return false;
            if(j<8&&(io_readhandlers[1][port]!=DMA_Read_Port||
                       io_writehandlers[1][port]!=DMA_Write_Port))return false;
        }
        for(unsigned j=0;j<8;++j){
            const unsigned port=0x80+i*8+j;
            if(io_readhandlers[0][port]!=DMA_Read_Port||
               io_writehandlers[0][port]!=DMA_Write_Port)return false;
        }
    }
    return true;
}

void DMA_Reset(Section* /*sec*/) {
	uint16_t i;

	DMA_FreeControllers();

	// LOG
	LOG(LOG_MISC,LOG_DEBUG)("DMA_Reset(): reinitializing DMA controller(s)");

	Section_prop * section=static_cast<Section_prop *>(control->GetSection("dosbox"));
	assert(section != NULL);

	DMA_SetWrapping(0xffff);

	/* NTS: parsing on reset means a reboot of the VM (and possibly other conditions) can permit
	 *      the user to change DMA emulation settings and have them take effect on VM reboot. */
	enable_2nd_dma = section->Get_bool("enable 2nd dma controller");
	enable_1st_dma = enable_2nd_dma || section->Get_bool("enable 1st dma controller");
	enable_dma_extra_page_registers = section->Get_bool("enable dma extra page registers");
	dma_page_register_writeonly = section->Get_bool("dma page registers write-only");
	allow_decrement_mode = section->Get_bool("allow dma address decrement");

    if (IS_PC98_ARCH) // DMA 4-7 do not exist on PC-98
        enable_2nd_dma = false;

    if (machine == MCH_PCJR) {
        LOG(LOG_MISC,LOG_DEBUG)("DMA is disabled in PCjr mode");
        enable_1st_dma = false;
        enable_2nd_dma = false;
        return;
    }

    {
        std::string s = section->Get_string("enable 128k capable 16-bit dma");

        if (s == "true" || s == "1")
            isadma128k = 1;
        else if (s == "false" || s == "0")
            isadma128k = 0;
        else
            isadma128k = -1;
    }

	if (enable_1st_dma)
		DmaControllers[0] = new DmaController(0);
	else
		DmaControllers[0] = NULL;

	if (enable_2nd_dma)
		DmaControllers[1] = new DmaController(1);
	else
		DmaControllers[1] = NULL;

    DMA_InstallControllerRoutes();

	/* FIXME: This should be in a separate EMS board init */
	for (i=0;i < LINK_START;i++) ems_board_mapping[i] = i;
}

void Init_DMA() {
	LOG(LOG_MISC,LOG_DEBUG)("Initializing DMA controller emulation");

	AddExitFunction(AddExitFunctionFuncPair(DMA_Destroy));
	AddVMEventFunction(VM_EVENT_RESET,AddVMEventFunctionFuncPair(DMA_Reset));
}

//save state support
extern void *GUS_DMA_Callback_Func;
extern void *SB_DSP_DMA_CallBack_Func;
extern void *SB_DSP_ADC_CallBack_Func;
extern void *SB_DSP_E2_DMA_CallBack_Func;
extern void *TandyDAC_DMA_CallBack_Func;


const void *dma_state_callback_table[] = {
	NULL,
	GUS_DMA_Callback_Func,
	SB_DSP_DMA_CallBack_Func,
	SB_DSP_ADC_CallBack_Func,
	SB_DSP_E2_DMA_CallBack_Func,
	TandyDAC_DMA_CallBack_Func
};


uint8_t POD_State_Find_DMA_Callback( Bitu addr )
{
	uint8_t size;

	size = sizeof(dma_state_callback_table) / sizeof(void *);
	for( int lcv=0; lcv<size; lcv++ ) {
		if( (Bitu) dma_state_callback_table[lcv] == addr ) return lcv;
	}


	// ERROR! Set debug breakpoint
	return 0xff;
}


Bitu POD_State_Index_DMA_Callback( uint8_t index )
{
	if (index >= sizeof(dma_state_callback_table) / sizeof(dma_state_callback_table[0]))
        return 0;
    return (Bitu) dma_state_callback_table[index];
}

// Logical channel record, separate from controller registers/EMS mapping.
// Destination width policy and callback registry are never imported pointers.
bool DmaChannel::LogicalBytes(std::string &bytes,bool install,bool encode) {
    auto next=*this;size_t at=4;bool ok=true;
    if(encode)bytes="DM02";
    else if(bytes.size()<4||bytes.compare(0,4,"DM02"))return false;
    auto field=[&](auto &value,unsigned width,uint64_t max){
        uint64_t n=encode?uint64_t(value):0;
        if(encode){for(unsigned j=0;j<width;++j)bytes.push_back(char(n>>(8*j)));}
        else {if(at+width>bytes.size()){ok=false;return;}
            for(unsigned j=0;j<width;++j)n|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);at+=width;}
        if(n>max)ok=false;
        if(!encode)value=static_cast<typename std::remove_reference<decltype(value)>::type>(n);
    };
    field(next.channum,1,7);field(next.DMA16,1,1);field(next.DMA16_PAGESHIFT,1,1);
    field(next.DMA16_ADDRMASK,4,UINT32_MAX);
    if(next.channum!=channum||next.DMA16!=DMA16||next.DMA16_PAGESHIFT!=DMA16_PAGESHIFT||
       next.DMA16_ADDRMASK!=DMA16_ADDRMASK)return false;
    field(next.pagebase,4,UINT32_MAX);field(next.pagenum,1,255);
    if(next.pagebase!=(uint32_t(next.pagenum>>next.DMA16_PAGESHIFT)<<(16+next.DMA16_PAGESHIFT)))return false;
    field(next.baseaddr,2,65535);field(next.curraddr,4,UINT32_MAX);
    field(next.basecnt,2,65535);field(next.currcnt,2,65535);
    field(next.transfer_mode,1,3);field(next.masked_by,1,3);
    field(next.increment,1,1);field(next.autoinit,1,1);field(next.masked,1,1);
    field(next.tcount,1,1);field(next.request,1,1);
    field(next.page_bank_increment_wraparound,1,255);
    if(next.page_bank_increment_wraparound!=0&&next.page_bank_increment_wraparound!=15&&
       next.page_bank_increment_wraparound!=240&&next.page_bank_increment_wraparound!=255)return false;
    uint8_t cb=0;
    if(encode){cb=POD_State_Find_DMA_Callback(Bitu(callback));if(cb==255)return false;}
    field(cb,1,5);
    // Callback context is logical guest state too: SB callbacks use this
    // card index, so preserving a fresh destination value misroutes dispatch.
    field(next.userData,8,UINT64_MAX);
    if((cb==2 || cb==3 || cb==4) && next.userData>1)return false;
    if(!ok||(!encode&&at!=bytes.size()))return false;
    if(!encode)next.callback=(DMA_CallBack)dma_state_callback_table[cb];
    if(install&&!encode)*this=next;
    return true;
}

// Controller cursor and all four channels form one staged logical unit.
// IO handles stay destination-owned; no port installation or callbacks run.
bool DmaController::LogicalBytes(std::string &bytes,bool install,bool encode) {
    if(ctrlnum>1)return false;
    for(unsigned j=0;j<4;++j)if(!DmaChannels[j]||
        DmaChannels[j]->channum!=ctrlnum*4+j)return false;
    DmaChannel staged[4]={*DmaChannels[0],*DmaChannels[1],*DmaChannels[2],*DmaChannels[3]};
    size_t at=6;bool cursor=flipflop;
    if(encode){bytes="DR01";bytes.push_back(char(ctrlnum));bytes.push_back(char(cursor));}
    else {
        if(bytes.size()<6||bytes.compare(0,4,"DR01")||
           uint8_t(bytes[4])!=ctrlnum||uint8_t(bytes[5])>1)return false;
        cursor=bytes[5]!=0;
    }
    for(unsigned j=0;j<4;++j){
        std::string channel;
        if(encode){
            if(!staged[j].LogicalBytes(channel,false,true)||channel.size()>65535)return false;
            bytes.push_back(char(channel.size()));bytes.push_back(char(channel.size()>>8));
            bytes+=channel;
        } else {
            if(bytes.size()-at<2)return false;
            size_t n=uint8_t(bytes[at])|(size_t(uint8_t(bytes[at+1]))<<8);at+=2;
            if(n>bytes.size()-at)return false;
            channel=bytes.substr(at,n);at+=n;
            if(!staged[j].LogicalBytes(channel,true,false))return false;
        }
    }
    if(!encode&&at!=bytes.size())return false;
    if(install&&!encode){
        for(unsigned j=0;j<4;++j)*DmaChannels[j]=staged[j];
        flipflop=cursor;
    }
    return true;
}

// Whole DMA data owner. Policy and installed controller inventory are
// destination requirements. Decode/allocate everything before fixed commit.
bool DMA_LogicalBytes(std::string &bytes,bool install,bool encode,
                                  std::function<bool()> *prepared) {
    std::string out="DA01";size_t at=4;bool ok=true;
    if(!encode&&(bytes.size()<4||bytes.compare(0,4,"DA01")))return false;
    auto field=[&](uint32_t &n,unsigned width){
        if(encode){for(unsigned j=0;j<width;++j)out.push_back(char(n>>(8*j)));}
        else {n=0;if(at>bytes.size()||width>bytes.size()-at){ok=false;return;}
            for(unsigned j=0;j<width;++j)n|=uint32_t(uint8_t(bytes[at++]))<<(8*j);}
    };
    const uint32_t policy[]={uint32_t(enable_dma_extra_page_registers),
        uint32_t(dma_page_register_writeonly),uint32_t(enable_1st_dma),
        uint32_t(enable_2nd_dma),uint32_t(allow_decrement_mode),uint32_t(isadma128k+1)};
    for(auto expected:policy){auto n=expected;field(n,1);if(n!=expected)return false;}
    uint32_t wrapping=dma_wrapping;field(wrapping,4);
    unsigned char extra[16];uint32_t mapping[LINK_START];
    for(unsigned j=0;j<16;++j){uint32_t n=dma_extra_page_registers[j];field(n,1);extra[j]=uint8_t(n);}
    for(unsigned j=0;j<LINK_START;++j){mapping[j]=ems_board_mapping[j];field(mapping[j],4);}
    // DM01 staging uses only plain channel data, never controller IO handles.
    std::vector<DmaChannel> channels;channels.reserve(8);
    bool cursors[2]={false,false};
    for(unsigned i=0;i<2;++i){
        uint32_t present=DmaControllers[i]?1:0,n=present;field(n,1);
        if(n!=present)return false;
        if(!present)continue;
        auto &controller=*DmaControllers[i];
        if(controller.ctrlnum!=i)return false;
        uint32_t cursor=controller.flipflop;field(cursor,1);if(cursor>1)return false;
        cursors[i]=cursor!=0;
        for(unsigned j=0;j<4;++j){
            auto *channel=controller.DmaChannels[j];
            if(!channel||channel->channum!=i*4+j)return false;
            channels.push_back(*channel);std::string record;
            uint32_t length=0;
            if(encode){if(!channel->LogicalBytes(record,false,true))return false;length=record.size();}
            field(length,2);
            if(encode)out+=record;
            else {
                if(!ok||at>bytes.size()||length>bytes.size()-at)return false;
                record=bytes.substr(at,length);at+=length;
                if(!channels.back().LogicalBytes(record,true,false))return false;
            }
        }
    }
    if(!ok||(!encode&&at!=bytes.size()))return false;
    if(encode){bytes.swap(out);return true;}
    if(install || prepared){
        std::array<DmaController*,2> controllers{{DmaControllers[0],DmaControllers[1]}};
        std::array<DmaChannel*,8> bindings{};
        std::array<DMA_CallBack,8> callbacks{};
        for(unsigned i=0;i<2;++i)if(controllers[i])for(unsigned j=0;j<4;++j){
            bindings[i*4+j]=controllers[i]->DmaChannels[j];
            callbacks[i*4+j]=bindings[i*4+j]->callback;
        }
        auto commit=[=](){
            const uint32_t current[]={uint32_t(enable_dma_extra_page_registers),
                uint32_t(dma_page_register_writeonly),uint32_t(enable_1st_dma),
                uint32_t(enable_2nd_dma),uint32_t(allow_decrement_mode),uint32_t(isadma128k+1)};
            for(unsigned i=0;i<6;++i)if(current[i]!=policy[i])return false;
            for(unsigned i=0;i<2;++i){
                if(DmaControllers[i]!=controllers[i])return false;
                if(controllers[i])for(unsigned j=0;j<4;++j){
                    auto *p=controllers[i]->DmaChannels[j];
                    if(p!=bindings[i*4+j] || p->callback!=callbacks[i*4+j])return false;
                }
            }
            size_t k=0;
            for(unsigned i=0;i<2;++i)if(controllers[i]){
                for(unsigned j=0;j<4;++j)*bindings[i*4+j]=channels[k++];
                controllers[i]->flipflop=cursors[i];
            }
            dma_wrapping=wrapping;
            std::copy(extra,extra+16,dma_extra_page_registers);
            std::copy(mapping,mapping+LINK_START,ems_board_mapping);
            return true;
        };
        if(prepared)*prepared=std::move(commit);else return commit();
    }
    return true;
}

bool DMA_LogicalBytes(std::string &bytes,bool install,bool encode) {
    return DMA_LogicalBytes(bytes,install,encode,nullptr);
}

void DmaChannel::SaveState( std::ostream& stream )
{
	uint8_t dma_callback;


	dma_callback = POD_State_Find_DMA_Callback( (Bitu) (callback) );
    if (dma_callback == 0xff) {
        stream.setstate(std::ios::failbit);
        return;
    }

	//******************************************
	//******************************************
	//******************************************

	// - pure data
	WRITE_POD( &pagebase, pagebase );
	WRITE_POD( &baseaddr, baseaddr );
	WRITE_POD( &curraddr, curraddr );
	WRITE_POD( &basecnt, basecnt );
	WRITE_POD( &currcnt, currcnt );
	WRITE_POD( &channum, channum );
	WRITE_POD( &pagenum, pagenum );
	WRITE_POD( &DMA16, DMA16 );
	WRITE_POD( &increment, increment );
	WRITE_POD( &autoinit, autoinit );
	//WRITE_POD( &trantype, trantype );
	WRITE_POD( &masked, masked );
	WRITE_POD( &tcount, tcount );
	WRITE_POD( &request, request );

	//******************************************
	//******************************************
	//******************************************

	// - reloc ptr (!!!)
	WRITE_POD( &dma_callback, dma_callback );
}

void DmaChannel::LoadState( std::istream& stream )
{
	uint8_t dma_callback = 0xff;

	//******************************************
	//******************************************
	//******************************************

	// - pure data
	READ_POD( &pagebase, pagebase );
	READ_POD( &baseaddr, baseaddr );
	READ_POD( &curraddr, curraddr );
	READ_POD( &basecnt, basecnt );
	READ_POD( &currcnt, currcnt );
	READ_POD( &channum, channum );
	READ_POD( &pagenum, pagenum );
	READ_POD( &DMA16, DMA16 );
	READ_POD( &increment, increment );
	READ_POD( &autoinit, autoinit );
	//READ_POD( &trantype, trantype );
	READ_POD( &masked, masked );
	READ_POD( &tcount, tcount );
	READ_POD( &request, request );

	//********************************
	//********************************
	//********************************

	// - reloc func ptr
	READ_POD( &dma_callback, dma_callback );


    // Null (index 0) is valid; unknown indices are not null callbacks.
    // Do not install any callback from an incomplete/corrupt component.
    if (!stream || dma_callback >=
            sizeof(dma_state_callback_table) / sizeof(dma_state_callback_table[0])) {
        stream.setstate(std::ios::failbit);
        return;
    }
    callback = (DMA_CallBack) POD_State_Index_DMA_Callback(dma_callback);
}


void DmaController::SaveState( std::ostream& stream )
{
	// - pure data
	WRITE_POD( &ctrlnum, ctrlnum );
	WRITE_POD( &flipflop, flipflop );

	for( int lcv=0; lcv<4; lcv++ ) {
		DmaChannels[lcv]->SaveState(stream);
	}
}


void DmaController::LoadState( std::istream& stream )
{
	// - pure data
	READ_POD( &ctrlnum, ctrlnum );
	READ_POD( &flipflop, flipflop );

	for( int lcv=0; lcv<4; lcv++ ) {
		DmaChannels[lcv]->LoadState(stream);
	}
}


namespace
{
	class SerializeDMA : public SerializeGlobalPOD
	{
	public:
		SerializeDMA() : SerializeGlobalPOD("DMA")
		{}

        bool describeFileMachine(SaveState::FileMachineDescription &description) const override {
            // Bounded IBM pair. Native handlers must already be installed; this
            // description never repairs dispatch or certifies runtime payloads.
            if(machine!=MCH_VGA || !DMA_FileRoutesValid() ||
               !enable_1st_dma || !enable_2nd_dma)return false;
            SaveState::FileMachineOwner owner;
            owner.instance="dma0";owner.model="dosbox-x.at-8237-pair";
            owner.model_schema=1;owner.hardware=true;
            auto number=[&](const char *name,uint64_t value) {
                SaveState::FileMachineValue v;v.name=name;
                v.type=SaveState::FileMachineValue::Type::unsigned_integer;
                v.number=value;owner.configuration.push_back(v);
            };
            number("extra_page_registers",enable_dma_extra_page_registers);
            number("page_register_writeonly",dma_page_register_writeonly);
            number("allow_decrement",allow_decrement_mode);
            number("isa_dma_128k_policy",isadma128k+1);
            number("primary_enabled",enable_1st_dma);
            number("secondary_enabled",enable_2nd_dma);
            description.owners.push_back(std::move(owner));
            description.resources.push_back({"dma0","port",0,16});
            description.resources.push_back({"dma0","port",0x80,16});
            for(unsigned port=0xc0;port<=0xde;port+=2)
                description.resources.push_back({"dma0","port",port,1});
            description.links.push_back({"dma0","memory","memory0"});
            // DM02 is a single bounded record; controller/channel fields and
            // mapping policy are installed solely by DMA, not fake subrecords.
            description.bindings.push_back({"dma0","DMA","","dma0",2});
            return true;
        }
        uint32_t fileSchema() const override {return 2;}
        const char *fileStateRejection() const override {
            // Only the selected VGA AT pair with its actual native routes.
            // Callback identities/policies/mapping remain codec prerequisites.
            if(machine!=MCH_VGA || !enable_1st_dma || !enable_2nd_dma ||
               !DMA_FileRoutesValid())return "dma_runtime_routes_rejected";
            std::string bytes;
            if(!DMA_LogicalBytes(bytes,false,true) || !DMA_LogicalBytes(bytes,false,false))
                return "dma_logical_state_rejected";
            return "";
        }
        bool validateFileBytes(const std::string &bytes) const override {
            if(!DMA_FileRoutesValid())return false;
            auto copy=bytes;return DMA_LogicalBytes(copy,false,false);
        }
        void getFileBytes(std::ostream &stream) override {
            std::string bytes;
            if(!DMA_FileRoutesValid()||!DMA_LogicalBytes(bytes,false,true)){
                stream.setstate(std::ios::failbit);return;
            }
            stream.write(bytes.data(),bytes.size());
        }
        bool installFileBytes(const std::string &bytes) override {
            if(!DMA_FileRoutesValid())return false;
            auto copy=bytes;return DMA_LogicalBytes(copy,true,false);
        }
        std::unique_ptr<SaveState::FileInstallStage> prepareFileInstall(const std::string &bytes) override {
            if(!DMA_FileRoutesValid())return {};
            struct Stage final : SaveState::FileInstallStage {
                std::function<bool()> apply;bool used=false;
                bool commit() noexcept override {
                    if(used)return false;used=true;
                    return DMA_FileRoutesValid() && apply();
                }
            };
            auto stage=std::unique_ptr<Stage>(new Stage);auto copy=bytes;
            if(!DMA_LogicalBytes(copy,false,false,&stage->apply))return {};
            return std::unique_ptr<SaveState::FileInstallStage>(stage.release());
        }

	private:
		void getBytes(std::ostream& stream) override
		{
			SerializeGlobalPOD::getBytes(stream);


			// - pure data
			WRITE_POD( &dma_wrapping, dma_wrapping );


			for( int lcv=0; lcv<2; lcv++ ) {
				// cga, tandy, pcjr = no 2nd controller
				if( !DmaControllers[lcv] ) continue;

				DmaControllers[lcv]->SaveState(stream);
			}


			// - pure data
			WRITE_POD( &ems_board_mapping, ems_board_mapping );
		}

		void setBytes(std::istream& stream) override
		{
			SerializeGlobalPOD::setBytes(stream);


			// - pure data
			READ_POD( &dma_wrapping, dma_wrapping );


			for( int lcv=0; lcv<2; lcv++ ) {
				// cga, tandy, pcjr = no 2nd controller
				if( !DmaControllers[lcv] ) continue;

				DmaControllers[lcv]->LoadState(stream);
			}


			// - pure data
			READ_POD( &ems_board_mapping, ems_board_mapping );
		}
	} dummy;
}

// Stable strict IO02 handler identities; no native pointers enter archive.
void IO_CheckpointRegistry_src_hardware_dma_cpp(std::vector<std::pair<IO_ReadHandler*,uint16_t>> &reads,
        std::vector<std::pair<IO_WriteHandler*,uint16_t>> &writes) {
    reads.push_back({DMA_Read_Port,3});
    writes.push_back({DMA_Write_Port,4});
}
