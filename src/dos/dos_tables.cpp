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


#include "dosbox.h"
#include "logging.h"
#include "mem.h"
#include "jfont.h"
#include "dos_inc.h"
#include "callback.h"
#include "control.h"
#include "render.h"
#include <assert.h>

extern int maxfcb;
extern bool gbk, chinasea;
extern Bitu DOS_PRIVATE_SEGMENT_Size;
#if !defined(OSFREE)
extern uint16_t desired_ems_segment;
#endif
extern bool private_segment_write_protect;
#if defined(USE_TTF)
extern bool ttf_dosv;
#endif

void CALLBACK_DeAllocate(Bitu in), makestdcp950table(), makeseacp951table();

std::list<DOS_GetMemLog_Entry> DOS_GetMemLog;

#ifdef _MSC_VER
#pragma pack(1)
#endif
struct DOS_TableCase {	
	uint16_t size;
	uint8_t chars[256];
}
GCC_ATTRIBUTE (packed);
#ifdef _MSC_VER
#pragma pack ()
#endif

RealPt DOS_DriveDataListHead=0;       // INT 2Fh AX=0803h DRIVER.SYS drive data table list
RealPt DOS_TableUpCase;
RealPt DOS_TableLowCase;
uint16_t cmd_line_seg;
// Initial table allocation extent survives later private-pool relocation.
static uint16_t checkpoint_tables_begin=0,checkpoint_tables_end=0;

static Bitu call_casemap = 0;

void DOS_Casemap_Free(void) {
    if (call_casemap != 0) {
        CALLBACK_DeAllocate(call_casemap);
        call_casemap = 0;
    }
}

static uint16_t dos_memseg=0;//DOS_PRIVATE_SEGMENT;

extern Bitu VGA_BIOS_SEG_END;
bool DOS_GetMemory_unmapped = false;

void DOS_GetMemory_reset() {
	dos_memseg = 0;
}

void DOS_FreeTableMemory()
{
    dos_memseg = DOS_PRIVATE_SEGMENT;
}

void DOS_GetMemory_reinit() {
    DOS_GetMemory_unmapped = false;
    DOS_GetMemory_reset();
}

void DOS_GetMemory_unmap() {
	if (DOS_PRIVATE_SEGMENT != 0) {
		LOG(LOG_DOSMISC,LOG_DEBUG)("Unmapping DOS private segment 0x%04x-0x%04x",DOS_PRIVATE_SEGMENT,DOS_PRIVATE_SEGMENT_END-1u);
		if (DOS_PRIVATE_SEGMENT >= 0xA000u) MEM_unmap_physmem((Bitu)DOS_PRIVATE_SEGMENT<<4u,((Bitu)DOS_PRIVATE_SEGMENT_END<<4u)-1u);
		DOS_GetMemory_unmapped = true;
		DOS_PRIVATE_SEGMENT_END = 0;
		DOS_PRIVATE_SEGMENT = 0;
		dos_memseg = 0;
	}
}

#if !defined(OSFREE)
bool DOS_User_Wants_UMBs() {
    const Section_prop* section = static_cast<Section_prop*>(control->GetSection("dos"));
    return section->Get_bool("umb");
}
#endif

#if !defined(OSFREE)
bool EMS_Active(void);
void Update_Get_Desired_Segment(void);
#endif

/* Some DOS games and demoscene stuff has fast and loose VRAM rendering code that can spill
 * past video RAM into whatever follows in C0000h. If the DOSBox private area is there, then
 * that sloppiness will corrupt whatever data structures and interrupts we put there and
 * cause crashes. To prevent that, we allow write-protecting the area (DOSBox-X can still
 * write to it using phys_writeb). */
void DOS_Private_UMB_Lock(const bool lock) {
	if (DOS_PRIVATE_SEGMENT >= 0xA000) {
		if (lock)
			MEM_map_ROM_physmem((Bitu)DOS_PRIVATE_SEGMENT<<4u,((Bitu)DOS_PRIVATE_SEGMENT_END<<4u)-1u);
		else
			MEM_map_RAM_physmem((Bitu)DOS_PRIVATE_SEGMENT<<4u,((Bitu)DOS_PRIVATE_SEGMENT_END<<4u)-1u);
	}
}

void DOS_GetMemory_Choose() {
	if (DOS_PRIVATE_SEGMENT == 0) {
		/* DOSBox-X non-compatible: Position ourself just past the VGA BIOS */
		/* NTS: Code has been arranged so that DOS kernel init follows BIOS INT10h init */
		DOS_PRIVATE_SEGMENT=(uint16_t)VGA_BIOS_SEG_END;

#if !defined(OSFREE)
		if (desired_ems_segment == 0) Update_Get_Desired_Segment();

		if (DOS_PRIVATE_SEGMENT == desired_ems_segment) {
			DOS_PRIVATE_SEGMENT += 0x1000; // FIXME
		}
#endif

		DOS_PRIVATE_SEGMENT_END= (uint16_t)(DOS_PRIVATE_SEGMENT + DOS_PRIVATE_SEGMENT_Size);

#if !defined(OSFREE)
		if (IS_PC98_ARCH && (desired_ems_segment == 0xD000)) {
			bool PC98_FM_SoundBios_Enabled(void);

			/* Do not let the private segment overlap with anything else after segment C800:0000 including the SOUND ROM at CC00:0000.
			 * Limiting to 32KB also leaves room for UMBs if enabled between C800:0000 and the EMS page frame at (usually) D000:0000 */
			unsigned int limit = 0xD000;

			if (PC98_FM_SoundBios_Enabled()) {
				// TODO: What about sound BIOSes larger than 16KB?
				if (limit > 0xCC00)
					limit = 0xCC00;
			}

			if (DOS_User_Wants_UMBs()) {
				// leave room for UMBs, things are cramped a bit in PC-98 mode
				if (limit > 0xC600)
					limit = 0xC600;
			}

			if (DOS_PRIVATE_SEGMENT_END > limit)
				DOS_PRIVATE_SEGMENT_END = limit;

			if (DOS_PRIVATE_SEGMENT >= DOS_PRIVATE_SEGMENT_END)
				E_Exit("Insufficient room in upper memory area for private area");
		}
#endif

		if (DOS_PRIVATE_SEGMENT >= 0xA000) {
			memset(GetMemBase()+((Bitu)DOS_PRIVATE_SEGMENT<<4u),0x00,(Bitu)(DOS_PRIVATE_SEGMENT_END-DOS_PRIVATE_SEGMENT)<<4u);

			if (private_segment_write_protect)
				MEM_map_ROM_physmem((Bitu)DOS_PRIVATE_SEGMENT<<4u,((Bitu)DOS_PRIVATE_SEGMENT_END<<4u)-1u);
			else
				MEM_map_RAM_physmem((Bitu)DOS_PRIVATE_SEGMENT<<4u,((Bitu)DOS_PRIVATE_SEGMENT_END<<4u)-1u);
		}

		LOG(LOG_DOSMISC,LOG_DEBUG)("DOS private segment set to 0x%04x-0x%04x",DOS_PRIVATE_SEGMENT,DOS_PRIVATE_SEGMENT_END-1);
	}
}

uint16_t DOS_GetMemory(uint16_t pages,const char *who) {
	if (who == NULL) who = "";
	if (dos_memseg == 0) {
		if (DOS_GetMemory_unmapped) E_Exit("DOS:Attempt to use DOS_GetMemory() when private area was unmapped by BOOT");
		if (DOS_PRIVATE_SEGMENT == 0) DOS_GetMemory_Choose();
		dos_memseg = DOS_PRIVATE_SEGMENT;
		if (dos_memseg == 0) E_Exit("DOS:DOS_GetMemory() before private area has been initialized");
	}

	if (((Bitu)pages+(Bitu)dos_memseg) > DOS_PRIVATE_SEGMENT_END) {
		LOG(LOG_DOSMISC,LOG_ERROR)("DOS_GetMemory(%u) failed for '%s' (alloc=0x%04x segment=0x%04x end=0x%04x)",
			pages,who,dos_memseg,DOS_PRIVATE_SEGMENT,DOS_PRIVATE_SEGMENT_END);
		E_Exit("DOS:Not enough memory for internal tables");
	}
	uint16_t page=dos_memseg;
	LOG(LOG_DOSMISC,LOG_DEBUG)("DOS_GetMemory(0x%04x pages,\"%s\") = 0x%04x",pages,who,page);

    {
        DOS_GetMemLog_Entry ent;

        ent.segbase = page;
        ent.pages = pages;
        ent.who = who;

        DOS_GetMemLog.push_back(ent);
    }

	dos_memseg+=pages;
	return page;
}

static Bitu DOS_CaseMapFunc(void) {
	//LOG(LOG_DOSMISC,LOG_ERROR)("Case map routine called : %c",reg_al);
	return CBRET_NONE;
}

static uint8_t country_info[0x22] = {
/* Date format      */  0x00, 0x00,
/* Currency string  */  0x24, 0x00, 0x00, 0x00, 0x00,
/* Thousands sep    */  0x2c, 0x00,
/* Decimal sep      */  0x2e, 0x00,
/* Date sep         */  0x2d, 0x00,
/* time sep         */  0x3a, 0x00,
/* currency form    */  0x00,
/* digits after dec */  0x02,
/* Time format      */  0x00,
/* Casemap          */  0x00, 0x00, 0x00, 0x00,
/* Data sep         */  0x2c, 0x00,
/* Reserved 5       */  0x00, 0x00, 0x00, 0x00, 0x00,
/* Reserved 5       */  0x00, 0x00, 0x00, 0x00, 0x00
};

static uint8_t country_info_pc98[0x22] = {
/* Date format      */  0x02, 0x00,
/* Currency string  */  0x5C, 0x00, 0x00, 0x00, 0x00,
/* Thousands sep    */  0x2c, 0x00,
/* Decimal sep      */  0x2e, 0x00,
/* Date sep         */  0x2d, 0x00,
/* time sep         */  0x3a, 0x00,
/* currency form    */  0x00,
/* digits after dec */  0x00,
/* Time format      */  0x01,
/* Casemap          */  0x00, 0x00, 0x00, 0x00,
/* Data sep         */  0x2c, 0x00,
/* Reserved 5       */  0x00, 0x00, 0x00, 0x00, 0x00,
/* Reserved 5       */  0x00, 0x00, 0x00, 0x00, 0x00
};

extern bool enable_dbcs_tables;
extern bool enable_filenamechar;
extern bool enable_collating_uppercase;

PhysPt DOS_Get_DPB(unsigned int dos_drive) {
    if (dos_drive >= DOS_DRIVES)
        return 0;

    return PhysMake(dos.tables.dpb,dos_drive*dos.tables.dpb_size);
}

#if !defined(OSFREE)
void SetupDBCSTable() {
    if (enable_dbcs_tables) {
        if (!dos.tables.dbcs) dos.tables.dbcs=RealMake(DOS_GetMemory(12,"dos.tables.dbcs"),0);

        // write a valid table, or else Windows 3.1 is unhappy.
        // Values are copied from INT 21h AX=6300h as returned by an MS-DOS 6.22 boot disk
        if (IS_PC98_ARCH || IS_JEGA_ARCH || IS_JDOSV || dos.loaded_codepage == 932) { // Japanese
            mem_writew(Real2Phys(dos.tables.dbcs)+0,0x0006);
            mem_writeb(Real2Phys(dos.tables.dbcs)+2,0x81);   // low/high DBCS pair 1
            mem_writeb(Real2Phys(dos.tables.dbcs)+3,0x9F);
            mem_writeb(Real2Phys(dos.tables.dbcs)+4,0xE0);   // low/high DBCS pair 2
            mem_writeb(Real2Phys(dos.tables.dbcs)+5,0xFC);
            mem_writed(Real2Phys(dos.tables.dbcs)+6,0);
        } else if (IS_PDOSV || dos.loaded_codepage == 936) { // Simplified Chinese
            mem_writew(Real2Phys(dos.tables.dbcs)+0,0x0004);
            mem_writeb(Real2Phys(dos.tables.dbcs)+2,gbk?0x81:0xA1);   // low/high DBCS pair
            mem_writeb(Real2Phys(dos.tables.dbcs)+3,0xFE);
            mem_writed(Real2Phys(dos.tables.dbcs)+4,0);
        } else if (IS_KDOSV || dos.loaded_codepage == 949) { // Korean
            mem_writew(Real2Phys(dos.tables.dbcs)+0,0x0004);
            mem_writeb(Real2Phys(dos.tables.dbcs)+2,0x81);   // low/high DBCS pair
            mem_writeb(Real2Phys(dos.tables.dbcs)+3,0xFE);
            mem_writed(Real2Phys(dos.tables.dbcs)+4,0);
        } else if (IS_TDOSV || dos.loaded_codepage == 950 || dos.loaded_codepage == 951) { // Traditional Chinese
            mem_writew(Real2Phys(dos.tables.dbcs)+0,0x0004);
            mem_writeb(Real2Phys(dos.tables.dbcs)+2,0x81);   // low/high DBCS pair
            mem_writeb(Real2Phys(dos.tables.dbcs)+3,0xFE);
            mem_writed(Real2Phys(dos.tables.dbcs)+4,0);
        } else {
            mem_writed(Real2Phys(dos.tables.dbcs),0);        //empty table
        }
    }
    else {
        dos.tables.dbcs=0;
    }
    if(dos.loaded_codepage == 950 && !chinasea) makestdcp950table();
    else if(dos.loaded_codepage == 951 && chinasea) makeseacp951table();
}
#endif

uint16_t seg_win_startup_info;

void DOS_SetupTables(void) {
	uint16_t seg;uint16_t i;
	dos.tables.tempdta=RealMake(DOS_GetMemory(4,"dos.tables.tempdta"),0);
	dos.tables.tempdta_fcbdelete=RealMake(DOS_GetMemory(4,"dos.tables.fcbdelete"),0);
	/* Create the DOS Info Block */
	dos_infoblock.SetLocation(DOS_INFOBLOCK_SEG); //c2woody
   
	/* create SDA */
	DOS_SDA(DOS_SDA_SEG,0).Init();

	/* For Tandy emulation, put the string "Tandy" somewhere in the DOS kernel.
	 * "The Train: Escape to Normandy" apparently detects Tandy hardware by
	 * whether or not the string "Tandy" appears in the first 64KB of base
	 * memory. [https://github.com/joncampbell123/dosbox-x/issues/5918].
	 *
	 * It does a REPNE SCASB in FFFF:0000 for the string "Tandy", which on the
	 * older hardware, wraps around to the base memory and finds it that way.
	 * Of course if you're on a 286 Tandy and the HMA is enabled, this isn't
	 * going to work, but, that's what the game does. */
	if(machine == MCH_TANDY) {
		seg = DOS_GetMemory(8,"Tandy signature");
		real_writeb(seg,0x00,'T');
		real_writeb(seg,0x01,'a');
		real_writeb(seg,0x02,'n');
		real_writeb(seg,0x03,'d');
		real_writeb(seg,0x04,'y');
		real_writeb(seg,0x05,0);
	}

	/* create a CON device driver */
	if(IS_DOSV) {
		seg = DOS_GetMemory(2, "device $IBMADSP");
		real_writew(seg,0x00,0x0000);			// next ptr
		real_writew(seg,0x02,DOS_CONDRV_SEG);	// next ptr
		real_writew(seg,0x04,0xc000);			// attributes
		real_writew(seg,0x06,0x0018);			// strategy routine
		real_writew(seg,0x08,0x001e);			// interrupt routine
		real_writed(seg,0x0a,0x4d424924);		// driver name
		real_writed(seg,0x0e,0x50534441);		// driver name
		real_writeb(seg,0x18,0x26);				// or word ptr es:[bx+03],0100h .. strategy
		real_writeb(seg,0x19,0x81);
		real_writeb(seg,0x1a,0x4f);
		real_writeb(seg,0x1b,0x03);
		real_writeb(seg,0x1c,0x00);
		real_writeb(seg,0x1d,0x01);
		real_writeb(seg,0x1e,0xcb);				// retf .. interrupt
		// Windows Startup Information Structure
		// Dummy data is required for the Microsoft version of Japanese Windows 3.1 in enhanced mode.
		seg_win_startup_info = DOS_GetMemory(2, "Windows startup information");
		real_writew(seg_win_startup_info,0x00,0x03);					// version major
		real_writew(seg_win_startup_info,0x01,0x00);					// version minor
		real_writed(seg_win_startup_info,0x02,0);						// next startup information
		real_writed(seg_win_startup_info,0x06,0);						// virtual device name
		real_writed(seg_win_startup_info,0x0a,0);						// virtual device reference data
		real_writew(seg_win_startup_info,0x0e,0x0012);					// instance data record offset
		real_writew(seg_win_startup_info,0x10,seg_win_startup_info);	// instance data record segment
		real_writew(seg_win_startup_info,0x12,0x001c);					// instance data offset
		real_writew(seg_win_startup_info,0x14,seg_win_startup_info);	// instance data segment
		real_writew(seg_win_startup_info,0x16,0x0004);					// instance data size
		real_writed(seg_win_startup_info,0x18,0);						// instance data table end
		real_writed(seg_win_startup_info,0x1c,0);						// instance data
		dos_infoblock.SetDeviceChainStart(RealMake(seg,0));
	}
	seg=DOS_CONDRV_SEG;
 	real_writed(seg,0x00,0xffffffff);	// next ptr
 	real_writew(seg,0x04,0x8013);		// attributes
  	real_writed(seg,0x06,0xffffffff);	// strategy routine
  	real_writed(seg,0x0a,0x204e4f43);	// driver name
  	real_writed(seg,0x0e,0x20202020);	// driver name
	if(!IS_DOSV) dos_infoblock.SetDeviceChainStart(RealMake(seg,0));

#if defined(USE_TTF)
	if(IS_DOSV || ttf_dosv) {
#else
	if(IS_DOSV) {
#endif
		cmd_line_seg = DOS_GetMemory(16, "command line buffer");
	}

	/* Create a fake Current Directory Structure */
	seg=DOS_CDS_SEG;
	real_writed(seg,0x00,0x005c3a43);
	dos_infoblock.SetCurDirStruct(RealMake(seg,0));

	/* Allocate DBCS DOUBLE BYTE CHARACTER SET LEAD-BYTE TABLE */
	dos.tables.dbcs = 0;
#if !defined(OSFREE)
	SetupDBCSTable();
#endif

#if !defined(OSFREE)
	/* FILENAME CHARACTER TABLE */
	if (enable_filenamechar) {
		dos.tables.filenamechar=RealMake(DOS_GetMemory(2,"dos.tables.filenamechar"),0);
		mem_writew(Real2Phys(dos.tables.filenamechar)+0x00,0x16);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x02,0x01);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x03,0x00);	// allowed chars from
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x04,0xff);	// ...to
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x05,0x00);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x06,0x00);	// excluded chars from
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x07,0x20);	// ...to
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x08,0x02);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x09,0x0e);	// number of illegal separators
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x0a,0x2e);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x0b,0x22);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x0c,0x2f);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x0d,0x5c);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x0e,0x5b);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x0f,0x5d);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x10,0x3a);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x11,0x7c);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x12,0x3c);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x13,0x3e);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x14,0x2b);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x15,0x3d);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x16,0x3b);
		mem_writeb(Real2Phys(dos.tables.filenamechar)+0x17,0x2c);
	}
	else
#endif
	{
		dos.tables.filenamechar = 0;
	}

#if !defined(OSFREE)
	/* COLLATING SEQUENCE TABLE + UPCASE TABLE*/
	// 256 bytes for col table, 128 for upcase, 4 for number of entries
	if (enable_collating_uppercase) {
		dos.tables.collatingseq=RealMake(DOS_GetMemory(25,"dos.tables.collatingseq"),0);
		mem_writew(Real2Phys(dos.tables.collatingseq),0x100);
		for (i=0; i<256; i++) mem_writeb(Real2Phys(dos.tables.collatingseq)+i+2,(uint8_t)i);
		dos.tables.upcase=dos.tables.collatingseq+258;
		mem_writew(Real2Phys(dos.tables.upcase),0x80);
		for (i=0; i<128; i++) mem_writeb(Real2Phys(dos.tables.upcase)+i+2,(uint8_t)0x80+i);
	}
	else
#endif
	{
		dos.tables.collatingseq = 0;
		dos.tables.upcase = 0;
	}

	/* Create a fake FCB SFT */
	seg=DOS_GetMemory(4,"Fake FCB SFT");
	real_writed(seg,0,0xffffffff);		//Last File Table
	real_writew(seg,4,maxfcb);			//File Table supports 100 files
	dos_infoblock.SetFCBTable(RealMake(seg,0));

	/* Create a fake DPB */
	dos.tables.dpb=DOS_GetMemory(((DOS_DRIVES*dos.tables.dpb_size)+15u)/16u,"dos.tables.dpb");

	if (dos.version.major >= 4)
		dos.tables.mediaid_offset=0x17;	//Media ID offset in DPB (MS-DOS 4.x-6.x)
	else
		dos.tables.mediaid_offset=0x16;	//Media ID offset in DPB (MS-DOS 1.x-3.x)

	dos.tables.mediaid=RealMake(dos.tables.dpb,dos.tables.mediaid_offset);
	for (i=0;i<DOS_DRIVES;i++) {
        real_writeb(dos.tables.dpb,i*dos.tables.dpb_size,(uint8_t)i);             // drive number
        real_writeb(dos.tables.dpb,i*dos.tables.dpb_size+1,(uint8_t)i);           // unit number
        real_writew(dos.tables.dpb,i*dos.tables.dpb_size+2,0x0200);     // bytes per sector
        real_writew(dos.tables.dpb,i*dos.tables.dpb_size+6,0x0001);     // reserved sectors at the beginning of the drive
        mem_writew(Real2Phys(dos.tables.mediaid)+i*dos.tables.dpb_size,0u);
        real_writew(dos.tables.dpb,i*dos.tables.dpb_size+(dos.version.major>=4?0x1F:0x1E),0xFFFF);      // number of free clusters or 0xFFFF if unknown

        // next DPB pointer
        if ((i+1) < DOS_DRIVES)
            real_writed(dos.tables.dpb,i*dos.tables.dpb_size+(dos.version.major>=4?0x19:0x18),RealMake(dos.tables.dpb,(i+1)*dos.tables.dpb_size));
        else
            real_writed(dos.tables.dpb,i*dos.tables.dpb_size+(dos.version.major>=4?0x19:0x18),0xFFFFFFFF); // ED4.EXE (provided by Yksoft1) expects this, or else loops forever
	}
	dos_infoblock.SetFirstDPB(RealMake(dos.tables.dpb,0));

	/* Create Device command packet area */
	dos.dcp = DOS_GetMemory(dos.dcp_size_seg, "External device command packet");

	/* Create a fake disk buffer head */
	seg=DOS_GetMemory(6,"Fake disk buffer head");
	for (uint8_t ct=0; ct<0x20; ct++) real_writeb(seg,ct,0);
	real_writew(seg,0x00,0xffff);		// forward ptr
	real_writew(seg,0x02,0xffff);		// backward ptr
	real_writeb(seg,0x04,0xff);			// not in use
	real_writeb(seg,0x0a,0x01);			// number of FATs
	real_writed(seg,0x0d,0xffffffff);	// pointer to DPB
	dos_infoblock.SetDiskBufferHeadPt(RealMake(seg,0));

	/* Set buffers to a nice value */
	dos_infoblock.SetBuffers(50,50);

	/* case map routine INT 0x21 0x38 */
	call_casemap = CALLBACK_Allocate();
	CALLBACK_Setup(call_casemap,DOS_CaseMapFunc,CB_RETF,"DOS CaseMap");
	/* Add it to country structure */
    if (IS_PC98_ARCH) {
        host_writed(country_info_pc98 + 0x12, CALLBACK_RealPointer(call_casemap));
        dos.tables.country=country_info_pc98;
    }
    else {
        host_writed(country_info + 0x12, CALLBACK_RealPointer(call_casemap));
        dos.tables.country=country_info;
    }

    /* Windows 95 FORMAT.COM does not use INT 21h to determine the boot drive. It uses
     * the List of Lists and reads it directly from this infoblock. This value matches
     * the hardcoded "C" drive the INT 21h emulation returns.
     *
     * No error checking of any kind is done by FORMAT.COM either, so if this value is
     * zero, it will try to query for "@:\\WINBOOT.SYS" which of course does not exist.
     *
     * I'm given the impression from DOS_FindDevice() that someone probably ran into
     * "@:" paths and did not understand this problem, which is fair enough. */
    dos_infoblock.SetBootDrive(3); /* Drive C: (TODO: Make configurable, or else initially set to Z: then re-set to the first drive mounted */

    /* PC-98 INT 1Bh device list (60:6Ch-7Bh).
     * For now, just write a fake list to satisfy any PC-98 game that
     * requires a "master disk" to run even if running from an HDI.
     * See also: [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20NEC%20PC%2d98/Collections/Undocumented%209801%2c%209821%20Volume%202%20%28webtech.co.jp%29/memdos%2etxt]
     * This is needed to run "Legend of Heroes III" */
    if (IS_PC98_ARCH) {
        // FIXME: This is just a fake list. At some point in the future, this
        //        list needs to reflect the state of all MOUNT/IMGMOUNT commands
        //        while in the DOS environment provided by this emulation.
        //
        //        The byte values seem to match drive letter assignment, as noted:
        //        [https://github.com/joncampbell123/dosbox-x/issues/1226]
        for (i=0;i < 0x10;i++) real_writeb(0x60,0x6C+i,0);
        real_writeb(0x60,0x6C,0xA0);    /* hard drive */
        real_writeb(0x60,0x6D,0x90);    /* floppy drive */
    }

    /* fake DRIVER.SYS data table list, to satisfy Windows 95 setup.
     * The list is supposed to be a linked list of drive BPBs, INT 13h info, etc.
     * terminated by offset 0xFFFF. For now, just point at a 0xFFFF.
     * Note that Windows 95 setup and SCANDISK.EXE have different criteria on
     * the return value of INT 2Fh AX=803h and returning without a pointer
     * really isn't an option. According to RBIL this interface is built into
     * MS-DOS. */
    DOS_DriveDataListHead = RealMake(DOS_GetMemory(1/*paragraph*/,"driver.sys.data.list"),0);
    mem_writew(Real2Phys(DOS_DriveDataListHead)+0x00,0xFFFF); /* list termination */
    mem_writew(Real2Phys(DOS_DriveDataListHead)+0x02,0xFFFF);
    checkpoint_tables_begin=DOS_PRIVATE_SEGMENT;
    checkpoint_tables_end=dos_memseg;
    mem_writew(Real2Phys(DOS_DriveDataListHead)+0x04,0x0000);
}

// save state support
void POD_Save_DOS_Tables( std::ostream& stream )
{
	// - pure data
	WRITE_POD( &DOS_TableUpCase, DOS_TableUpCase );
	WRITE_POD( &DOS_TableLowCase, DOS_TableLowCase );

	WRITE_POD( &dos_memseg, dos_memseg );
}

void POD_Load_DOS_Tables( std::istream& stream )
{
	// - pure data
	READ_POD( &DOS_TableUpCase, DOS_TableUpCase );
	READ_POD( &DOS_TableLowCase, DOS_TableLowCase );

	READ_POD( &dos_memseg, dos_memseg );
}

// Logical table/private allocator record, never the host allocation log.
// Callback ownership is destination reconstruction: require matching native ID,
// never install a serialized callback into the destination callback registry.
bool DOS_CheckpointInstallTables(const std::string &bytes,bool apply) {
    if(bytes.size()!=32 || bytes.compare(0,4,"DTB2"))return false;
    size_t at=4;
    auto word=[&](unsigned count){uint32_t v=0;for(unsigned i=0;i<count;i++)
        v|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);return v;};
    const uint16_t begin=word(2),end=word(2),next=word(2),cmd=word(2);
    const uint32_t upper=word(4),lower=word(4),drive=word(4),callback=word(4);
    const uint16_t initial=word(2),initial_end=word(2);
    if(!initial || initial>=initial_end || initial!=checkpoint_tables_begin ||
       initial_end!=checkpoint_tables_end)return false;
    const auto owns=[&](uint32_t first,uint32_t size){
        return (first>=uint32_t(begin)*16u && first+size<=uint32_t(next)*16u) ||
               (initial!=begin && first>=uint32_t(initial)*16u && first+size<=uint32_t(initial_end)*16u);
    };
    if(DOS_GetMemory_unmapped || !begin || begin>=end || next<begin || next>end ||
       begin!=DOS_PRIVATE_SEGMENT || end!=DOS_PRIVATE_SEGMENT_END || callback!=call_casemap)return false;
    // These two owners are allocated from the private table segment. Zero is
    // retained for an uninitialized optional record; no guessed relocation.
    if(cmd && !owns(uint32_t(cmd)*16u,256u))return false;
    const uint32_t drive_phys=(drive>>16)*16u+(drive&65535u);
    if(drive && !owns(drive_phys,6u))return false;
    if(cmd && drive && drive_phys<uint32_t(cmd)*16u+256u &&
       uint32_t(cmd)*16u<drive_phys+6u)return false;
    if(!apply)return true;
    DOS_TableUpCase=upper;DOS_TableLowCase=lower;DOS_DriveDataListHead=drive;
    cmd_line_seg=cmd;dos_memseg=next;return true;
}

bool DOS_CheckpointCaptureTables(std::string &out) {
    if(call_casemap>UINT32_MAX)return false;
    std::string bytes("DTB2",4);
    auto word=[&](uint32_t v,unsigned count){for(unsigned i=0;i<count;i++)
        bytes.push_back(char((v>>(8*i))&255));};
    word(DOS_PRIVATE_SEGMENT,2);word(DOS_PRIVATE_SEGMENT_END,2);
    word(dos_memseg,2);word(cmd_line_seg,2);
    word(DOS_TableUpCase,4);word(DOS_TableLowCase,4);
    word(DOS_DriveDataListHead,4);word(static_cast<uint32_t>(call_casemap),4);
    word(checkpoint_tables_begin,2);word(checkpoint_tables_end,2);
    if(!DOS_CheckpointInstallTables(bytes,false))return false;
    out.swap(bytes);return true;
}

// Cross-owner guest allocations must fit the SAVED allocation cursor, not merely
// the destination's larger reserved private region. Observation only.
bool DOS_CheckpointTablesOwnBytes(const std::string &bytes,uint16_t segment,unsigned offset,unsigned size) {
    if(!DOS_CheckpointInstallTables(bytes,false))return false;
    if(!segment || !size)return false;
    const auto word=[&](size_t at){return unsigned(static_cast<unsigned char>(bytes[at])) |
        (unsigned(static_cast<unsigned char>(bytes[at+1]))<<8);};
    const unsigned begin=word(4),next=word(8);
    const uint64_t start=uint64_t(segment)*16u+offset;
    const auto within=[&](unsigned first,unsigned end){
        return start>=uint64_t(first)*16u && start<=uint64_t(end)*16u &&
               uint64_t(size)<=uint64_t(end)*16u-start;
    };
    if(!within(begin,next) && !(word(28)!=begin && within(word(28),word(30))))return false;
    // The independently allocated MSCDEX buffer must not alias known table
    // owners. Byte ranges preserve nonzero far offsets in the DRIVER.SYS head.
    const uint64_t first=start,last=first+size;
    const unsigned cmd=word(10)*16u;
    const uint32_t list=uint32_t(word(20)) | (uint32_t(word(22))<<16);
    const unsigned head=(list>>16)*16u+(list&65535u);
    const auto overlaps=[&](unsigned owner,unsigned size) {
        return first<owner+size && owner<last;
    };
    return (!cmd || !overlaps(cmd,256)) && (!list || !overlaps(head,6));
}

// Optional MSCDEX buffer uses paragraph allocation; SDA uses exact far bytes.
bool DOS_CheckpointTablesOwnRange(const std::string &bytes,uint16_t segment,unsigned paragraphs) {
    if(!segment)return DOS_CheckpointInstallTables(bytes,false);
    if(paragraphs>UINT32_MAX/16u)return false;
    return DOS_CheckpointTablesOwnBytes(bytes,segment,0,paragraphs*16u);
}

// Host country data is mutable DOS state, not guest RAM. Callback bytes are
// destination-owned and must never be imported as a serialized address.
bool DOS_CheckpointCountry(std::string &bytes,bool capture,bool apply) {
    uint8_t *owner=dos.tables.country;
    const unsigned kind=owner==country_info?1:owner==country_info_pc98?2:0;
    if(!kind)return false;
    if(capture) {
        std::string value(35,0);value[0]=char(kind);
        for(unsigned i=0;i<34;i++)if(i<0x12 || i>=0x16)value[i+1]=char(owner[i]);
        bytes.swap(value);return true;
    }
    if(bytes.size()!=35 || static_cast<unsigned char>(bytes[0])!=kind)return false;
    for(unsigned i=0x12;i<0x16;i++)if(bytes[i+1])return false;
    if(apply)for(unsigned i=0;i<34;i++)if(i<0x12 || i>=0x16)owner[i]=static_cast<unsigned char>(bytes[i+1]);
    return true;
}

// Logical DOS_Block table coordinates. Contents belong to the RAM component;
// the native pointers/geometry must be restored with that component, not left
// at the fresh process's allocations. Caller holds the stopped-state lease.
bool DOS_CheckpointTablePointers(std::string &bytes,const std::string &tables,bool capture,bool apply) {
    if(tables.size()!=32 || tables.compare(0,4,"DTB2"))return false;
    const auto table_word=[&](size_t at) {
        return unsigned(static_cast<unsigned char>(tables[at])) |
            (unsigned(static_cast<unsigned char>(tables[at+1]))<<8);
    };
    const uint32_t begin=table_word(4)*16u,end=table_word(8)*16u;
    if(!begin || begin>end)return false;
    if(capture) {
        std::string value("DTP1",4);
        auto put=[&](uint32_t v,unsigned count){for(unsigned i=0;i<count;i++)value.push_back(char(v>>(8*i)));};
        put(dos.tables.mediaid,4);put(dos.tables.tempdta,4);put(dos.tables.tempdta_fcbdelete,4);
        put(dos.tables.dbcs,4);put(dos.tables.filenamechar,4);put(dos.tables.collatingseq,4);put(dos.tables.upcase,4);
        put(dos.tables.dpb,2);put(dos.tables.dpb_size,2);put(dos.tables.mediaid_offset,2);
        if(!DOS_CheckpointTablePointers(value,tables,false,false))return false;
        bytes.swap(value);return true;
    }
    if(bytes.size()!=38 || bytes.compare(0,4,"DTP1"))return false;
    size_t at=4;
    auto get=[&](unsigned count){uint32_t v=0;for(unsigned i=0;i<count;i++)v|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);return v;};
    const uint32_t media=get(4),temp=get(4),fcb=get(4),dbcs=get(4),filename=get(4),collating=get(4),upper=get(4);
    const uint32_t dpb=get(2),stride=get(2),offset=get(2);
    // Match the destination's configured DPB layout, not an arbitrary serialized
    // stride used by later guest DOS calls. Coordinates may differ from fresh boot.
    if(stride!=dos.tables.dpb_size || offset!=dos.tables.mediaid_offset || stride<offset+2u ||
       !dpb || (media>>16)!=dpb || (media&65535u)!=offset ||
       (!collating)!=(!upper) || (collating && (uint64_t(collating)+258u>UINT32_MAX || upper!=collating+258u)))return false;
    const auto phys=[](uint32_t ptr){return (ptr>>16)*16u+(ptr&65535u);};
    const uint32_t starts[]={phys(temp),phys(fcb),phys(dbcs),phys(filename),phys(collating),dpb*16u};
    const uint32_t sizes[]={64,64,dbcs?192u:0u,filename?32u:0u,collating?400u:0u,DOS_DRIVES*stride};
    if(!temp || !fcb)return false;
    for(unsigned i=0;i<6;i++)if(sizes[i]) {
        if(!DOS_CheckpointTablesOwnBytes(tables,uint16_t(starts[i]>>4),starts[i]&15u,sizes[i]))return false;
        for(unsigned j=0;j<i;j++)if(sizes[j] && starts[i]<starts[j]+sizes[j] && starts[j]<starts[i]+sizes[i])return false;
    }
    if(!apply)return true;
    dos.tables.mediaid=media;dos.tables.tempdta=temp;dos.tables.tempdta_fcbdelete=fcb;
    dos.tables.dbcs=dbcs;dos.tables.filenamechar=filename;dos.tables.collatingseq=collating;dos.tables.upcase=upper;
    dos.tables.dpb=static_cast<uint16_t>(dpb);return true;
}
