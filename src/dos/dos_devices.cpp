#include <limits>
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


#include <string.h>

#include "control.h"
#include "dosbox.h"
#include "callback.h"
#include "regs.h"
#include "mem.h"
#include "bios.h"
#include "dos_inc.h"
#include "support.h"
#include "parport.h"
#include "drives.h" //Wildcmp
#include "render.h"
/* Include all the devices */

unsigned int BeepDuration();

#include "dev_con.h"
#include <fstream>
#include <stdexcept>

#if (!defined(WIN32) && defined(C_SDL2)) || defined(MACOSX)
typedef char host_cnv_char_t;
host_cnv_char_t *CodePageGuestToHost(const char *s);
#endif

DOS_Device * Devices[DOS_DEVICES] = {NULL};
extern std::map<int, int> lowboxdrawmap;
extern int dos_clipboard_device_access;
extern bool morelen, halfwidthkana, showdbcs;
extern const char * dos_clipboard_device_name;
bool isDBCSCP(), shiftjis_lead_byte(int c);
#if !defined(OSFREE)
extern unsigned int extdev_read_limit;
extern unsigned int extdev_write_limit;
bool Network_IsNetworkResource(const char * filename), TTF_using(void);
#endif
bool CodePageGuestToHostUTF16(uint16_t *d/*CROSS_LEN*/,const char *s/*CROSS_LEN*/);


bool DOS_ExtDevice::CheckSameDevice(uint16_t seg, uint16_t s_off, uint16_t i_off) {
	if(seg == ext.segment && s_off == ext.strategy && i_off == ext.interrupt) {
		return true;
	}
	return false;
}

/* This function is optimized for use with read/write and ioctl read/write commands for character devices */
uint16_t DOS_ExtDevice::CallRWIODeviceFunction(uint8_t command, uint8_t length, uint16_t seg, uint16_t offset, uint16_t size) {
	uint16_t oldbx = reg_bx;
	uint16_t oldds = SegValue(ds);
	uint16_t oldes = SegValue(es);

	real_writeb(dos.dcp, 0, length);
	real_writeb(dos.dcp, 1, 0);
	real_writeb(dos.dcp, 2, command);
	real_writew(dos.dcp, 3, 0);
	real_writed(dos.dcp, 5, 0);
	real_writed(dos.dcp, 9, 0);
	if (length >= 20) { // this code is used below for input/output status which does not use these fields
		real_writeb(dos.dcp, 13, 0);
		real_writew(dos.dcp, 14, offset);
		real_writew(dos.dcp, 16, seg);
		real_writew(dos.dcp, 18, size);
	}

	reg_bx = 0;
	SegSet16(ds, ext.segment);
	SegSet16(es, dos.dcp);
	CALLBACK_RunRealFar(ext.segment, ext.strategy);
	CALLBACK_RunRealFar(ext.segment, ext.interrupt);
	reg_bx = oldbx;
	SegSet16(es, oldes);
	SegSet16(ds, oldds);

	return real_readw(dos.dcp, 3);
}

bool DOS_ExtDevice::ReadFromControlChannel(PhysPt bufptr,uint16_t size,uint16_t * retcode) {
	if(ext.attribute & DeviceAttributeFlags::SupportsIoctl) {
		// IOCTL INPUT
		if((CallRWIODeviceFunction(DEVFUNC_IOCTL_READ, 26, (uint16_t)(bufptr >> 4), (uint16_t)(bufptr & 0x000f), size) & 0x8000) == 0) {
			*retcode = real_readw(dos.dcp, 18);
			return true;
		}
	}
	return false;
}

bool DOS_ExtDevice::WriteToControlChannel(PhysPt bufptr,uint16_t size,uint16_t * retcode) {
	if(ext.attribute & DeviceAttributeFlags::SupportsIoctl) {
		// IOCTL OUTPUT
		if((CallRWIODeviceFunction(DEVFUNC_IOCTL_WRITE, 26, (uint16_t)(bufptr >> 4), (uint16_t)(bufptr & 0x000f), size) & 0x8000) == 0) {
			*retcode = real_readw(dos.dcp, 18);
			return true;
		}
	}
	return false;
}

bool DOS_ExtDevice::Read(uint8_t * data,uint16_t * size) {
	PhysPt bufptr = (dos.dcp << 4) + 32;

	if (dos.dcp_size_seg <= 2) return false;

	unsigned int batch_size = (dos.dcp_size_seg - 2) << 4;
	unsigned int todo = *size;
	unsigned int done = 0;
	unsigned int rd;
#if !defined(OSFREE)
	if (extdev_read_limit && batch_size > extdev_read_limit)
		batch_size = extdev_read_limit;
#endif
	const auto inproc = [bufptr, &todo, &done, &rd, &data, this](const unsigned int batch_size) {
		rd = 0;

		if (CallRWIODeviceFunction(DEVFUNC_READ, 26, dos.dcp + 2/*2 paras = 32 bytes*/, 0, batch_size) & 0x8000/*error*/)
			return;

		rd = real_readw(dos.dcp, 18);/*how much was read?*/
		if (rd > batch_size) {
			LOG(LOG_MISC,LOG_DEBUG)("Device driver read too much data!");
			rd = 0;
			return;
		}
		for (unsigned int c=0;c < rd;c++) data[c] = mem_readb(bufptr+c);
		todo -= rd;
		data += rd;
		done += rd;
	};

	while (todo >= batch_size) {
		inproc(batch_size);
		if (rd != batch_size) {
			*size = done;
			return false;
		}
	}

	if (todo != 0) {
		inproc(todo);
		if (rd != todo) {
			*size = done;
			return false;
		}
	}

	*size = done;
	return true;
}

bool DOS_ExtDevice::Write(const uint8_t * data,uint16_t * size) {
	PhysPt bufptr = (dos.dcp << 4) + 32;

	if (dos.dcp_size_seg <= 2) return false;

	unsigned int batch_size = (dos.dcp_size_seg - 2) << 4;
	unsigned int todo = *size;
	unsigned int done = 0;
	unsigned int wd;
#if !defined(OSFREE)
	if (extdev_write_limit && batch_size > extdev_write_limit)
		batch_size = extdev_write_limit;
#endif
	const auto inproc = [bufptr, &todo, &done, &wd, &data, this](const unsigned int batch_size) {
		wd = 0;

		for (unsigned int c=0;c < batch_size;c++) mem_writeb(bufptr+c,data[c]);
		if (CallRWIODeviceFunction(DEVFUNC_WRITE, 26, dos.dcp + 2/*2 paras = 32 bytes*/, 0, batch_size) & 0x8000/*error*/)
			return;

		wd = real_readw(dos.dcp, 18);/*how much was written?*/
		if (wd > batch_size) {
			LOG(LOG_MISC,LOG_DEBUG)("Device driver wrote too much data!");
			wd = 0;
			return;
		}
		todo -= wd;
		data += wd;
		done += wd;
	};

	while (todo >= batch_size) {
		inproc(batch_size);
		if (wd != batch_size) {
			*size = done;
			return false;
		}
	}

	if (todo != 0) {
		inproc(todo);
		if (wd != todo) {
			*size = done;
			return false;
		}
	}

	*size = done;
	return true;

}

bool DOS_ExtDevice::Close() {
	return true;
}

bool DOS_ExtDevice::Seek(uint32_t * pos,uint32_t type) {
	(void)pos;//UNUSED
	(void)type;//UNUSED
	return true;
}

uint16_t DOS_ExtDevice::GetInformation(void) {
	uint16_t ret = DeviceInfoFlags::ExternalDevice;
	if (ext.attribute & DeviceAttributeFlags::CharacterDevice)   ret |= DeviceInfoFlags::Device;
	if (ext.attribute & DeviceAttributeFlags::SupportsIoctl)     ret |= DeviceInfoFlags::IoctlSupport;
	if (ext.attribute & DeviceAttributeFlags::SupportsRemovable) ret |= DeviceInfoFlags::OpenCloseSupport;
	ret |= ext.attribute & DeviceAttributeFlags::CoreDevicesMask;
	return ret;
}

uint8_t DOS_ExtDevice::GetStatus(bool input_flag) {
	uint16_t status;
	if(input_flag) {
		// INPUT STATUS
		status = CallRWIODeviceFunction(DEVFUNC_INPUT_STATUS, 13, 0, 0, 0);
	} else {
		// OUTPUT STATUS
		status = CallRWIODeviceFunction(DEVFUNC_OUTPUT_STATUS, 13, 0, 0, 0);
	}
	// check NO ERROR & BUSY
	if((status & 0x8200) == 0) {
		return 0xff;
	}
	return 0x00;
}

uint32_t DOS_CheckExtDevice(const char *name, bool already_flag) {
	uint32_t addr = dos_infoblock.GetStartOfDeviceChain();
	uint16_t seg, off;
	uint16_t next_seg, next_off;
	uint16_t no;
	char devname[8 + 1];

	seg = addr >> 16;
	off = addr & 0xffff;
	/* The chain lives in guest memory and ends only at FFFF:FFFF. A DOS program that overwrites a device header (or a chain that was
	 * never closed) must not hang the emulator: give up after more links than any real chain has. */
	unsigned int links = 0;
	while(1) {
		if(++links > 1024) return 0;
		no = real_readw(seg, off + 4);
		next_seg = real_readw(seg, off + 2);
		next_off = real_readw(seg, off);
		if(no & 0x8000) {
			for(no = 0 ; no < 8 ; no++) {
				if((devname[no] = real_readb(seg, off + 10 + no)) <= 0x20) {
					devname[no] = 0;
					break;
				}
			}
			devname[8] = 0;
			if(!strcmp(name, devname)) {
				if(already_flag) {
					for(no = 0 ; no < DOS_DEVICES ; no++) {
						if(Devices[no]) {
							if(Devices[no]->GetInformation() & DeviceInfoFlags::ExternalDevice) {
								if(((DOS_ExtDevice *)Devices[no])->CheckSameDevice(seg, real_readw(seg, off + 6), real_readw(seg, off + 8))) {
									return 0;
								}
							}
						}
					}
				}
				// Exclude the default CON and NUL
				if(real_readd(seg, off + 6) == 0 || real_readd(seg, off + 6) == 0xffffffff) {
					return 0;
				}
				return (uint32_t)seg << 16 | (uint32_t)off;
			}
		}
		if(next_seg == 0xffff && next_off == 0xffff) {
			break;
		}
		seg = next_seg;
		off = next_off;
	}
	return 0;
}

static void DOS_CheckOpenExtDevice(const char *name) {
	uint32_t addr;

	if((addr = DOS_CheckExtDevice(name, true)) != 0) {
		LOG(LOG_MISC,LOG_DEBUG)("Found external device driver '%s' (%x:%x), adding", name, addr >> 16, addr & 0xffff);
		DOS_ExtDevice *device = new DOS_ExtDevice(name, addr >> 16, addr & 0xffff);
		DOS_AddDevice(device);
	}
}

class device_NUL : public DOS_Device {
public:
	device_NUL() { SetName("NUL"); };
	bool Read(uint8_t * data,uint16_t * size) override {
        (void)data; // UNUSED
		*size = 0; //Return success and no data read.
//		LOG(LOG_IOCTL,LOG_NORMAL)("%s:READ",GetName());
		return true;
	}
	bool Write(const uint8_t * data,uint16_t * size) override {
        (void)data; // UNUSED
        (void)size; // UNUSED
//		LOG(LOG_IOCTL,LOG_NORMAL)("%s:WRITE",GetName());
		return true;
	}
	bool Seek(uint32_t * pos,uint32_t type) override {
        (void)type;
        (void)pos;
//		LOG(LOG_IOCTL,LOG_NORMAL)("%s:SEEK",GetName());
		return true;
	}
	bool Close() override { return true; }
	uint16_t GetInformation(void) override { return DeviceInfoFlags::Device | DeviceInfoFlags::Nul; }
	bool ReadFromControlChannel(PhysPt bufptr,uint16_t size,uint16_t * retcode) override { (void)bufptr; (void)size; (void)retcode; return false; }
	bool WriteToControlChannel(PhysPt bufptr,uint16_t size,uint16_t * retcode) override { (void)bufptr; (void)size; (void)retcode; return false; }
};

#if !defined(OSFREE)
class device_PRN : public DOS_Device {
public:
	device_PRN() {
		SetName("PRN");
	}
	bool Read(uint8_t * data,uint16_t * size) override {
        (void)data; // UNUSED
        (void)size; // UNUSED
		DOS_SetError(DOSERR_ACCESS_DENIED);
		return false;
	}
	bool Write(const uint8_t * data,uint16_t * size) override {
		for(int i = 0; i < 9; i++) {
			// look up a parallel port
			if(parallelPortObjects[i] != NULL) {
				// send the data
				for (uint16_t j=0; j<*size; j++) {
					if(!parallelPortObjects[i]->Putchar(data[j])) return false;
				}
				return true;
			}
		}
		return false;
	}
	bool Seek(uint32_t * pos,uint32_t type) override {
        (void)type; // UNUSED
		*pos = 0;
		return true;
	}
	uint16_t GetInformation(void) override {
		return DeviceInfoFlags::Device | DeviceInfoFlags::Binary;
	}
	bool Close() override {
		return false;
	}
};
#endif

uint16_t cpMap[512] = { // Codepage is standard 437
	0x0020, 0x263a, 0x263b, 0x2665, 0x2666, 0x2663, 0x2660, 0x2219, 0x25d8, 0x25cb, 0x25d9, 0x2642, 0x2640, 0x266a, 0x266b, 0x263c,
	0x25ba, 0x25c4, 0x2195, 0x203c, 0x00b6, 0x00a7, 0x25ac, 0x21a8, 0x2191, 0x2193, 0x2192, 0x2190, 0x221f, 0x2194, 0x25b2, 0x25bc,
	0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027, 0x0028, 0x0029, 0x002a, 0x002b, 0x002c, 0x002d, 0x002e, 0x002f,
	0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037, 0x0038, 0x0039, 0x003a, 0x003b, 0x003c, 0x003d, 0x003e, 0x003f,
	0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047, 0x0048, 0x0049, 0x004a, 0x004b, 0x004c, 0x004d, 0x004e, 0x004f,
	0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 0x005a, 0x005b, 0x005c, 0x005d, 0x005e, 0x005f,
	0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006a, 0x006b, 0x006c, 0x006d, 0x006e, 0x006f,
	0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078, 0x0079, 0x007a, 0x007b, 0x007c, 0x007d, 0x007e, 0x2302,
	0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7, 0x00ea, 0x00eb, 0x00e8, 0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5,
	0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9, 0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192,
	0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba, 0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510,		// 176 - 223 line/box drawing
	0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f, 0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567,
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b, 0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580,
	0x03b1, 0x00df, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4, 0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6, 0x03b5, 0x2229,
	0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248, 0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0, 0x0020,

	0x211e, 0x2120, 0x2122, 0x00ae, 0x00a9, 0x00a4, 0x2295, 0x2299, 0x2297, 0x2296, 0x2a38, 0x21d5, 0x21d4, 0x21c4, 0x2196, 0x2198,		// Second bank for WP extended charset
	0x2197, 0x2199, 0x22a4, 0x22a5, 0x22a2, 0x22a3, 0x2213, 0x2243, 0x2260, 0x2262, 0x00b3, 0x00be, 0x0153, 0x0152, 0x05d0, 0x05d1,
	0x0000, 0x2111, 0x211c, 0x2200, 0x2207, 0x29cb, 0x0394, 0x039b, 0x03a0, 0x039e, 0x03a8, 0x05d2, 0x03b3, 0x03b7, 0x03b9, 0x03ba,
	0x03bb, 0x03bd, 0x03c1, 0x03a5, 0x03c9, 0x03be, 0x03b6, 0x02bf, 0x03c5, 0x03c8, 0x03c2, 0x2113, 0x03c7, 0x222e, 0x0178, 0x00cf,
	0x00cb, 0x2227, 0x00c1, 0x0107, 0x0106, 0x01f5, 0x013a, 0x00cd, 0x0139, 0x0144, 0x0143, 0x00d3, 0x0155, 0x0154, 0x015b, 0x015a,
	0x00da, 0x00fd, 0x00dd, 0x017a, 0x0179, 0x00c0, 0x00c8, 0x00cc, 0x00d2, 0x00d9, 0x0151, 0x0150, 0x0171, 0x0170, 0x016f, 0x016e,
	0x010b, 0x010a, 0x0117, 0x0116, 0x0121, 0x0120, 0x0130, 0x017c, 0x017b, 0x00c2, 0x0109, 0x0108, 0x00ca, 0x011d, 0x011c, 0x0125,
	0x0124, 0x00ce, 0x0135, 0x0134, 0x00d4, 0x015d, 0x015c, 0x00db, 0x0175, 0x0174, 0x0177, 0x0176, 0x00e3, 0x00c3, 0x0129, 0x0128,
	0x00f5, 0x00d5, 0x0169, 0x0168, 0x0103, 0x0102, 0x011f, 0x011e, 0x016d, 0x016c, 0x010d, 0x010c, 0x010f, 0x010e, 0x011b, 0x011a,
	0x013e, 0x013d, 0x0148, 0x0147, 0x0159, 0x0158, 0x0161, 0x0160, 0x0165, 0x0164, 0x017e, 0x017d, 0x00f0, 0x0122, 0x0137, 0x0136,
	0x013c, 0x013b, 0x0146, 0x0145, 0x0157, 0x0156, 0x015f, 0x015e, 0x0163, 0x0162, 0x00df, 0x0133, 0x0132, 0x00f8, 0x00d8, 0x2218,
	0x0123, 0x0000, 0x01f4, 0x01e6, 0x2202, 0x0000, 0x0020, 0x2309, 0x2308, 0x230b, 0x230a, 0x23ab, 0x2320, 0x2321, 0x23a9, 0x23a8,
	0x23ac, 0x01e7, 0x2020, 0x2021, 0x201e, 0x222b, 0x222a, 0x2282, 0x2283, 0x2288, 0x2289, 0x2286, 0x2287, 0x220d, 0x2209, 0x2203,
	0x21d1, 0x21d3, 0x21d0, 0x21d2, 0x25a1, 0x2228, 0x22bb, 0x2234, 0x2235, 0x2237, 0x201c, 0x201d, 0x2026, 0x03b8, 0x0101, 0x0113,
	0x0100, 0x0112, 0x012b, 0x012a, 0x014d, 0x014c, 0x016b, 0x016a, 0x0105, 0x0104, 0x0119, 0x0118, 0x012f, 0x012e, 0x0173, 0x0172,
	0x0111, 0x0110, 0x0127, 0x0126, 0x0167, 0x0166, 0x0142, 0x0141, 0x0140, 0x013f, 0x00fe, 0x00de, 0x014a, 0x014b, 0x0149, 0x0000
};

uint16_t cpMap_PC98[256] = {
//  0       1       2       3       4       5       6       7
    0x0020, 0x2401, 0x2402, 0x2403, 0x2404, 0x2405, 0x2406, 0x2407,                 // 0x00-0x07   Except NUL, control chars have small letters spelling out the ASCII control code
    0x2408, 0x2409, 0x240A, 0x240B, 0x240C, 0x240D, 0x240E, 0x240F,                 // 0x08-0x0F   i.e. CR is ␍. The mapping here does not EXACTLY render as it does on real hardware.
    0x2410, 0x2411, 0x2412, 0x2413, 0x2414, 0x2415, 0x2416, 0x2417,                 // 0x10-0x17
    0x2418, 0x2419, 0x241A, 0x241B, 0x2192, 0x2190, 0x2191, 0x2193,                 // 0x18-0x1F   The last 4 are single-wide arrows
    0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027,                 // 0x20-0x27
    0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,                 // 0x28-0x2F
    0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,                 // 0x30-0x37
    0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F,                 // 0x38-0x3F
    0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,                 // 0x40-0x47
    0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F,                 // 0x48-0x4F
    0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057,                 // 0x50-0x57
    0x0058, 0x0059, 0x005A, 0x005B, 0x00A5, 0x005D, 0x005E, 0x005F,                 // 0x58-0x5F   0x5C = Yen
    0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067,                 // 0x60-0x67
    0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,                 // 0x68-0x6F
    0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077,                 // 0x70-0x77
    0x0078, 0x0079, 0x007A, 0x007B, 0x007C, 0x007D, 0x007E, 0x0020,                 // 0x78-0x7F   0x7F = Does not display as anything
    0x2581, 0x2582, 0x2583, 0x2584, 0x2585, 0x2586, 0x2587, 0x2588,                 // 0x80-0x87   Block characters, vertical 1/8 to 8/8
    0x258F, 0x258E, 0x258D, 0x258C, 0x258B, 0x258A, 0x2589, 0x253C,                 // 0x88-0x8F   Block characters, horizontal 1/8 to 7/8
    0x2534, 0x252C, 0x2524, 0x251C, 0x0020, 0x2500, 0x2502, 0x2595,                 // 0x90-0x97
    0x250C, 0x2510, 0x2514, 0x2518, 0x256D, 0x256E, 0x2570, 0x256F,                 // 0x98-0x9F
    0x0020, 0xFF61, 0xFF62, 0xFF63, 0xFF64, 0xFF65, 0xFF66, 0xFF67,                 // 0xA0-0xA7   0xA0 = Nothing. 0xA1-0xDF = Single-wide Katakana
    0xFF68, 0xFF69, 0xFF6A, 0xFF6B, 0xFF6C, 0xFF6D, 0xFF6E, 0xFF6F,                 // 0xA8-0xAF
    0xFF70, 0xFF71, 0xFF72, 0xFF73, 0xFF74, 0xFF75, 0xFF76, 0xFF77,                 // 0xB0-0xB7
    0xFF78, 0xFF79, 0xFF7A, 0xFF7B, 0xFF7C, 0xFF7D, 0xFF7E, 0xFF7F,                 // 0xB8-0xBF
    0xFF80, 0xFF81, 0xFF82, 0xFF83, 0xFF84, 0xFF85, 0xFF86, 0xFF87,                 // 0xC0-0xC7
    0xFF88, 0xFF89, 0xFF8A, 0xFF8B, 0xFF8C, 0xFF8D, 0xFF8E, 0xFF8F,                 // 0xC8-0xCF
    0xFF90, 0xFF91, 0xFF92, 0xFF93, 0xFF94, 0xFF95, 0xFF96, 0xFF97,                 // 0xD0-0xD7
    0xFF98, 0xFF99, 0xFF9A, 0xFF9B, 0xFF9C, 0xFF9D, 0xFF9E, 0xFF9F,                 // 0xD8-0xDF
    0x2550, 0x255E, 0x256A, 0x2561, 0x0020, 0x0020, 0x0020, 0x0020,                 // 0xE0-0xE7   FIXME: E0h-E3h is an approximation. Find Unicode approx. for E4h-E7h
    0x2660, 0x2665, 0x2666, 0x2663, 0x25CF, 0x25CB, 0x2571, 0x2572,                 // 0xE8-0xEF
    0x2573, 0x0020, 0x5E74, 0x6708, 0x65E5, 0x0020, 0x5206, 0x0020,                 // 0xF0-0xF7   FIXME: What is F1h, F5h, F7h?
    0x0020, 0x0020, 0x0020, 0x0020, 0x005C, 0x0020, 0x0020, 0x0020                  // 0xF8-0xFF   0xFC = Backslash
};

#if !defined(OSFREE)
bool getClipboard();
bool lastwrite = false;
uint32_t cPointer = 0, fPointer;
extern uint32_t clipSize;
extern uint8_t *clipAscii;
class device_CLIP : public DOS_Device {
private:
	char	tmpAscii[20];
	char	tmpUnicode[20];
	std::string rawdata;				// the raw data sent to CLIP$...
	virtual void CommitData() {
		if (cPointer>0) {
			if (!clipSize)
				getClipboard();
			if (cPointer>clipSize)
				cPointer=clipSize;
			if (clipSize) {
				if (rawdata.capacity() < 100000)
					rawdata.reserve(100000);
				std::string temp=std::string((char *)clipAscii).substr(0, cPointer);
				if (temp[temp.length()-1]!='\n') temp+="\n";
				rawdata.insert(0, temp);
				clipSize=0;
			}
			cPointer=0;
		}
		FILE* fh = fopen(tmpAscii, "wb");			// Append or write to ASCII file
		if (fh)
			{
			fwrite(rawdata.c_str(), rawdata.size(), 1, fh);
			fclose(fh);
			fh = fopen(tmpUnicode, "w+b");			// The same for Unicode file (it's eventually read)
			if (fh)
				{
				char text[3];
				bool lead = false;
				uint16_t uname[4];
				uint8_t pchr = 0;
				fprintf(fh, "\xff\xfe");											// It's a Unicode text file
				for (uint32_t i = 0; i < rawdata.size(); i++)
					{
					if (lead) {
						lead = false;
						if (pchr && isKanji2(rawdata[i]&0xff)) {
							text[0]=pchr&0xff;
							text[1]=rawdata[i]&0xff;
							text[2]=0;
							uname[0]=0;
							uname[1]=0;
							if ((IS_JDOSV || dos.loaded_codepage == 932) && del_flag && (text[1] & 0xFF) == 0x7F) text[1]++;
							if (CodePageGuestToHostUTF16(uname,text)) {
								fwrite(uname, 1, 2, fh);
								continue;
							} else
								fwrite(cpMap+pchr, 1, 2, fh);
						} else
							fwrite(cpMap+pchr, 1, 2, fh);
						pchr = 0;
					} else if ((IS_PC98_ARCH && shiftjis_lead_byte(rawdata[i]&0xff)) || (isDBCSCP() && isKanji1(rawdata[i]&0xff))) {
						pchr = rawdata[i];
						lead = true;
						continue;
					}
					uint16_t textChar =  (uint8_t)rawdata[i];
					switch (textChar)
						{
					case 9:																// Tab
					case 12:															// Formfeed
						fwrite(&textChar, 1, 2, fh);
						break;
					case 10:															// Linefeed (combination)
					case 13:
#if defined(WIN32)
						fwrite("\x0d\x00\x0a\x00", 1, 4, fh);
#else
						fwrite("x0a\x00", 1, 2, fh);
#endif
						if (i < rawdata.size() -1 && textChar == 23-rawdata[i+1])
							i++;
						break;
					default:
						if (textChar >= 32)												// Forget about further control characters?
							fwrite(cpMap+textChar, 1, 2, fh);
						break;
						}
					}
				}
			}
		if (!fh)
			{
			rawdata.clear();
			return;
			}
#if defined(WIN32)
		if (OpenClipboard(NULL))
			{
			if (EmptyClipboard())
				{
				int bytes = ftell(fh);
				HGLOBAL hCbData = GlobalAlloc(0, bytes);
				uint8_t* pChData = (uint8_t*)GlobalLock(hCbData);
				if (pChData)
					{
					fseek(fh, 2, SEEK_SET);											// Skip Unicode signature
					fread(pChData, 1, bytes-2, fh);
					pChData[bytes-2] = 0;
					pChData[bytes-1] = 0;
					SetClipboardData(CF_UNICODETEXT, hCbData);
					GlobalUnlock(hCbData);
					}
				}
			CloseClipboard();
			}
#elif defined(C_SDL2) || defined(MACOSX)
            std::ifstream in(tmpAscii);
            std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            std::string result="";
            std::istringstream iss(contents.c_str());
            for (std::string token; std::getline(iss, token); ) {
                if (token.size() && token.back() == 13) token.pop_back();
                char* uname = CodePageGuestToHost(token.c_str());
                result+=(uname!=NULL?std::string(uname):token)+std::string(1, 10);
            }
            if (result.size()&&result.back()==10) result.pop_back();
#if defined(C_SDL2)
            SDL_SetClipboardText(result.c_str());
#else
            bool SetClipboard(std::string value);
            SetClipboard(result);
#endif
#endif
		fclose(fh);
		remove(tmpAscii);
		remove(tmpUnicode);
		rawdata.clear();
		return;
	}
public:
    // Privacy contract CL02: no clipboard content/history is archive state.
    // Discard pending guest writes without CommitData or touching host clipboard.
    // No lazy host read occurs here; a later explicit Read/Seek is normal use.
    bool checkpointLogical(std::string &out) const {out="CL02";return true;}
    bool restoreLogical(const std::string &bytes,bool apply) {
        if(bytes!="CL02")return false;
        if(!apply)return true;
        clearCheckpointCache();return true;
    }
    void clearCheckpointCache() noexcept {
        free(clipAscii);clipAscii=nullptr;clipSize=0;
        cPointer=0;fPointer=0;lastwrite=false;rawdata.clear();
    }

	device_CLIP() {
		SetName(*dos_clipboard_device_name?dos_clipboard_device_name:"CLIP$");
		strcpy(tmpAscii, "#clip$.asc");
		strcpy(tmpUnicode, "#clip$.txt");
	}
	bool Read(uint8_t * data,uint16_t * size) override {
		if(control->SecureMode()||!(dos_clipboard_device_access==2||dos_clipboard_device_access==4)) {
			*size = 0;
			return true;
		}
		lastwrite=false;
		if (!clipSize)																// If no data, we have to read the Windows CLipboard (clipSize gets reset on device close)
			{
			getClipboard();
			fPointer = 0;
			}
		if (fPointer >= clipSize)
			*size = 0;
		else if (fPointer+*size > clipSize)
			*size = (uint16_t)(clipSize-fPointer);
		if (*size > 0) {
			memmove(data, clipAscii+fPointer, *size);
			fPointer += *size;
		}
		return true;
	}
	bool Write(const uint8_t * data,uint16_t * size) override {
		if(control->SecureMode()||!(dos_clipboard_device_access==3||dos_clipboard_device_access==4)) {
			DOS_SetError(DOSERR_ACCESS_DENIED);
			return false;
		}
		lastwrite=true;
        const uint8_t* datasrc = (uint8_t*)data;
		uint8_t * datadst = (uint8_t *) data;

		int numSpaces = 0;
		for (uint16_t idx = *size; idx; idx--)
			{
			if (*datasrc == ' ')														// Put spaces on hold
				numSpaces++;
			else
				{
				if (numSpaces && *datasrc != 0x0a && *datasrc != 0x0d)					// Spaces on hold and not end of line
					while (numSpaces--)
						*(datadst++) = ' ';
				numSpaces = 0;
				*(datadst++) = *datasrc;
				}
			datasrc++;
			}
		while (numSpaces--)
			*(datadst++) = ' ';
		if (uint16_t newsize = (uint16_t)(datadst - data))									// If data
			{
			if (rawdata.capacity() < 100000)											// Prevent repetitive size allocations
				rawdata.reserve(100000);
			rawdata.append((char *)data, newsize);
			}
		return true;
	}
	bool Seek(uint32_t * pos,uint32_t type) override {
		if(control->SecureMode()||!(dos_clipboard_device_access==2||dos_clipboard_device_access==4)) {
			*pos = 0;
			return true;
		}
		lastwrite=false;
		if (clipSize == 0)																// No data yet
			{
			getClipboard();
			fPointer =0;
			}
		int32_t newPos;
		switch (type)
			{
		case 0:																			// Start of file
			newPos = *pos;
			break;
		case 1:																			// Current file position
			newPos = fPointer+*pos;
			break;
		case 2:																			// End of file
			newPos = clipSize+*pos;
			break;
		default:
			{
			DOS_SetError(DOSERR_FUNCTION_NUMBER_INVALID);
			return false;
			}
			}
		if (newPos > (int32_t)clipSize)													// Different from "real" Files
			newPos = clipSize;
		else if (newPos < 0)
			newPos = 0;
		*pos = newPos;
		cPointer = newPos;
		fPointer = newPos;
		return true;
	}
	bool Close() override {
		if(control->SecureMode()||dos_clipboard_device_access<2)
			return false;
		clipSize = 0;																	// Reset clipboard read
		rawdata.erase(rawdata.find_last_not_of(" \n\r\t")+1);							// Remove trailing white space
		if (!rawdata.size()&&!lastwrite)												// Nothing captured/to do
			return false;
		lastwrite=false;
		int len = (int)rawdata.size();
		if (len > 2 && rawdata[len-3] == 0x0c && rawdata[len-2] == 27 && rawdata[len-1] == 64)	// <ESC>@ after last FF?
			rawdata.erase(len-2, 2);
		CommitData();
		return true;
	}
	uint16_t GetInformation(void) override {
		return DeviceInfoFlags::Device | DeviceInfoFlags::EofOnInput | DeviceInfoFlags::Binary;
	}
};

// A clipboard cache is shared across DOS handles, so it has one installer,
// independent of registry slot metadata. Never query the host during preflight.
namespace {
static device_CLIP *DOS_CheckpointClipboardOwner() {
    device_CLIP *found=nullptr;
    for(Bitu i=0;i<DOS_DEVICES;++i)if(auto *candidate=dynamic_cast<device_CLIP*>(Devices[i])){
        if(found || typeid(*candidate)!=typeid(device_CLIP) ||
           candidate->GetDeviceNumber()!=i || !candidate->GetName() ||
           !*candidate->GetName())return nullptr;
        found=candidate;
    }
    return found;
}
class SerializeClipboardDevice : public SerializeGlobalPOD {
public:
    SerializeClipboardDevice():SerializeGlobalPOD("ClipboardDevice"){}
    uint32_t fileSchema() const override {return 2;}
    const char *fileStateRejection() const override {
        return DOS_CheckpointClipboardOwner()?"":
            "clipboard_device_owner_unresolved";
    }
    bool describeFileMachine(SaveState::FileMachineDescription &description) const override {
        auto *owner=DOS_CheckpointClipboardOwner();if(!owner)return false;
        SaveState::FileMachineOwner model;
        model.instance="clipboard0";model.model="dosbox-x.dos-clipboard-device";
        model.model_schema=2;model.hardware=false;
        SaveState::FileMachineValue name;
        name.name="device_name";name.type=SaveState::FileMachineValue::Type::text;
        name.text=owner->GetName();model.configuration.push_back(name);
        SaveState::FileMachineValue access;
        access.name="access";access.type=SaveState::FileMachineValue::Type::unsigned_integer;
        access.number=dos_clipboard_device_access;
        if(dos_clipboard_device_access<1 || dos_clipboard_device_access>4)return false;
        model.configuration.push_back(access);
        SaveState::FileMachineValue secure;
        secure.name="secure_mode";secure.type=SaveState::FileMachineValue::Type::boolean;
        secure.number=control->SecureMode();model.configuration.push_back(secure);
        description.owners.push_back(model);
        description.links.push_back({"clipboard0","dos-device-registry","dos0"});
        description.bindings.push_back({"clipboard0","ClipboardDevice","","clipboard0",2});
        return true;
    }
    bool validateFileBytes(const std::string &bytes) const override {
        auto *owner=DOS_CheckpointClipboardOwner();return owner && owner->restoreLogical(bytes,false);
    }
    void getFileBytes(std::ostream &out) override {
        auto *owner=DOS_CheckpointClipboardOwner();std::string bytes;
        if(!owner || !owner->checkpointLogical(bytes)){out.setstate(std::ios::failbit);return;}
        out.write(bytes.data(),bytes.size());
    }
    bool installFileBytes(const std::string &bytes) override {
        auto *owner=DOS_CheckpointClipboardOwner();return owner && owner->restoreLogical(bytes,true);
    }
    std::unique_ptr<SaveState::FileInstallStage> prepareFileInstall(const std::string &bytes) override {
        auto *owner=DOS_CheckpointClipboardOwner();
        if(!owner || !owner->restoreLogical(bytes,false))return {};
        struct Stage final : SaveState::FileInstallStage {
            device_CLIP *owner=nullptr;bool used=false;
            bool commit() noexcept override {
                if(used)return false;used=true;
                if(DOS_CheckpointClipboardOwner()!=owner)return false;
                owner->clearCheckpointCache();return true;
            }
        };
        auto stage=std::unique_ptr<Stage>(new Stage);stage->owner=owner;
        return std::unique_ptr<SaveState::FileInstallStage>(stage.release());
    }
} clipboard_device_state;
}

#endif

bool DOS_Device::Read(uint8_t * data,uint16_t * size) {
	return Devices[devnum]->Read(data,size);
}

bool DOS_Device::Write(const uint8_t * data,uint16_t * size) {
	// Enables console capture with VZ editor resident and xscript
	if(IS_PC98_ARCH && Devices[devnum]->IsName("CON")) {
		uint16_t keep_ax = reg_ax;
		for(uint16_t n = 0 ; n < *size ; n++) {
			reg_al = *data++;
			CALLBACK_RunRealInt(0x29);
		}
		reg_ax = keep_ax;
		return true;
	}
	return Devices[devnum]->Write(data,size);
}

bool DOS_Device::Seek(uint32_t * pos,uint32_t type) {
	return Devices[devnum]->Seek(pos,type);
}

bool DOS_Device::Close() {
	return Devices[devnum]->Close();
}

uint16_t DOS_Device::GetInformation(void) {
	return Devices[devnum]->GetInformation();
}

void DOS_Device::SetInformation(uint16_t info) {
	if(Devices[devnum]->IsName("CON") && !(Devices[devnum]->GetInformation() & DeviceInfoFlags::ExternalDevice)) {
		Devices[devnum]->SetInformation(info);
	}
}

bool DOS_Device::ReadFromControlChannel(PhysPt bufptr,uint16_t size,uint16_t * retcode) {
	return Devices[devnum]->ReadFromControlChannel(bufptr,size,retcode);
}

bool DOS_Device::WriteToControlChannel(PhysPt bufptr,uint16_t size,uint16_t * retcode) {
	return Devices[devnum]->WriteToControlChannel(bufptr,size,retcode);
}

uint8_t DOS_Device::GetStatus(bool input_flag) {
	uint16_t info = Devices[devnum]->GetInformation();
	if(info & DeviceInfoFlags::ExternalDevice) {
		return Devices[devnum]->GetStatus(input_flag);
	}
	return (info & DeviceInfoFlags::EofOnInput) ? 0x00 : 0xff;
}

DOS_File::DOS_File(const DOS_File& orig) : flags(orig.flags), open(orig.open), attr(orig.attr),
time(orig.time), date(orig.date), refCtr(orig.refCtr), hdrive(orig.hdrive) {
	if(orig.name) {
		name=new char [strlen(orig.name) + 1];strcpy(name,orig.name);
	}
}

DOS_File& DOS_File::operator= (const DOS_File& orig) {
    if (this != &orig) {
        flags = orig.flags;
        time = orig.time;
        date = orig.date;
        attr = orig.attr;
        refCtr = orig.refCtr;
        open = orig.open;
        hdrive = orig.hdrive;
        drive = orig.drive;
        newtime = orig.newtime;
        if (name) {
            delete[] name; name = nullptr;
        }
        if (orig.name) {
            name = new char[strlen(orig.name) + 1]; strcpy(name, orig.name);
        }
    }
    return *this;
}

uint8_t DOS_FindDevice(char const * name) {
	/* should only check for the names before the dot and spacepadded */
	char fullname[DOS_PATHLENGTH];uint8_t drive;
	bool ime_flag = false;
//	if(!name || !(*name)) return DOS_DEVICES; //important, but makename does it

	// NTS: If a program is trying to open paths like "@:\\WINBOOT.SYS" the most likely
	//      reason is that it's a Microsoft program like FORMAT.COM and it's reading
	//      locations in the DOS kernel that are supposed to hold the drive letter of
	//      the boot drive, but carry zero instead.
	//
	//      "@:" paths are a sign the program is possibly trying to read files from
	//      the boot device but is using nonstandard means to determine that i.e.
	//      not using INT 21h AX=3305h as documented for MS-DOS 4.0 or higher.
	//      Real MS-DOS probably does not accept "@:" drive paths and neither should
	//      we.
	//
	//      The other reason for this rejection is that the code that was here to
	//      convert "@:" to normal paths did not initialize local variable "drive"
	//      and Windows 95 FORMAT.COM requesting "@:\\WINBOOT.SYS" prior to this fix
	//      sometimes caused a segfault.
	if(*name == '@' && *(name + 1) == ':') {
		LOG_MSG("DOS_FindDevice(): Rejecting path '%s'. @: paths are not valid. It may be a sign the program is attempting to locate the boot drive in an undocumented manner not supported by this emulator",name);
		return DOS_DEVICES;
		//ime_flag = true;   // FIXME: <- Why?
	} else {
		if (!DOS_MakeName(name,fullname,&drive)) return DOS_DEVICES;
	}
	char* name_part = strrchr_dbcs(fullname,'\\');
#if defined(WIN32) && !(defined(__MINGW32__) && !defined(__MINGW64_VERSION_MAJOR))
 #if !defined(OSFREE)
    if(Network_IsNetworkResource(name))
		name_part = fullname;
	else
 #endif
#endif
	if(name_part) {
		*name_part++ = 0;
		//Check validity of leading directory.
		if(!Drives[drive]->TestDir(fullname) && !strcasecmp(name_part, "NUL")) return DOS_DEVICES; //can be invalid
	} else name_part = fullname;

	char* dot = strrchr(name_part,'.');
	if(dot) *dot = 0; //no ext checking

	DOS_CheckOpenExtDevice(name_part);
	for(int index = DOS_DEVICES - 1 ; index >= 0 ; index--) {
		if(Devices[index]) {
			if(Devices[index]->GetInformation() & DeviceInfoFlags::ExternalDevice) {
				if(WildFileCmp(name_part, Devices[index]->name)) {
					if(DOS_CheckExtDevice(name_part, false) != 0) {
						return index;
					} else {
						LOG(LOG_MISC,LOG_DEBUG)("Remove external device driver '%s', no longer in the device chain",name);
						delete Devices[index];
						Devices[index] = nullptr;
						break;
					}
				}
			} else {
				break;
			}
		}
	}
	if(ime_flag) {
		return DOS_DEVICES;
	}

	static char com[5] = { 'C','O','M','1',0 };
	static char lpt[5] = { 'L','P','T','1',0 };
	// AUX is alias for COM1 and PRN for LPT1
	// A bit of a hack. (but less than before).
	// no need for casecmp as makename returns uppercase
	if (strcmp(name_part, "AUX") == 0) name_part = com;
	if (strcmp(name_part, "PRN") == 0) name_part = lpt;

	/* loop through devices */
	for(uint8_t index = 0;index < DOS_DEVICES;index++) {
		if (Devices[index]) {
			if (WildFileCmp(name_part,Devices[index]->name)) return index;
		}
	}
	return DOS_DEVICES;
}

void DOS_AddDevice(DOS_Device * adddev) {
//Caller creates the device. We store a pointer to it
//TODO Give the Device a real handler in low memory that responds to calls
	if (adddev == NULL) E_Exit("DOS_AddDevice() with null ptr");
	for(Bitu i = 0; i < DOS_DEVICES; i++) {
		if (Devices[i] == NULL){
//			LOG_MSG("DOS_AddDevice() %s (%p)",adddev->name,(void*)adddev);
			Devices[i] = adddev;
			Devices[i]->SetDeviceNumber(i);
			return;
		}
	}
	E_Exit("DOS_AddDevice(): Too many devices added");
}

static void DelDeviceUpdateFiles(const char * deviceName) {
	for (uint8_t handle = 0; handle < DOS_FILES; handle++) {
		DOS_File* file = Files[handle];
		if (file && !strcmp(file->name, deviceName)) {
//			LOG_MSG("Closing %s (%p)",file->name,(void*)file);
			/* DOS_CloseFile() takes care of bookkeeping, including updating
			 * Files. However, we cannot allow references to remain to the
			 * device that we are about to delete. So, we force the reference
			 * counter to be 1. If we do not, DOS_Device::Close() may be called
			 * by DOS_CloseFile() for a deleted device (and crash the process). */
			file->refCtr = 1;
			if (!DOS_CloseFile(handle, true))
				LOG_MSG("WARNING: DOS_CloseFile() failed to close %s",deviceName);
		}
	}
}

void DOS_DelDevice(DOS_Device * dev) {
// We will destroy the device if we find it in our list.
	if (dev == NULL) return E_Exit("DOS_DelDevice() with null ptr");

	/* We should match names, because neither files nor devices have a proper
	 * ID. The address of neither DOS_File nor DOS_Device objects is a proper
	 * ID, because the objects can be copied. Note that device names are
	 * unique, but that separate DOS_File objects can refer to the same device.
	 * - dbjh */
	DelDeviceUpdateFiles(dev->name);

	for (Bitu i = 0; i < DOS_DEVICES; i++) {
		if (Devices[i] != NULL) { /* This code sets Devices[i] to NULL after delete on device name match so don't assume it's non-NULL! */
			if (!strcmp(Devices[i]->name, dev->name)) {
//				LOG_MSG("DOS_DelDevice() %s (%p)",dev->name,(void*)dev);
				delete Devices[i];
				Devices[i] = nullptr;
				return;
			}
		}
	}

	/* hm. unfortunately, too much code in DOSBox assumes that we delete the object.
	 * prior to this fix, failure to delete caused a memory leak */
	LOG_MSG("WARNING: DOS_DelDevice() failed to match device object '%s' (%p). Deleting anyway",dev->name,(void*)dev);
	delete dev;
}

void DOS_ShutdownDevices(void) {
	for (Bitu i=0;i < DOS_DEVICES;i++) {
		if (Devices[i] != NULL) {
//			LOG_MSG("DOS: Shutting down device %s (%p)\n",Devices[i]->name,(void*)Devices[i]);
			delete Devices[i];
			Devices[i] = NULL;
		}
	}

    /* NTS: CON counts as a device */
    if (IS_PC98_ARCH) update_pc98_function_row(0);
}

// INT 29h emulation needs to keep track of CON
device_CON *DOS_CON = NULL;

bool ANSI_SYS_installed() {
    if (DOS_CON != NULL)
        return DOS_CON->ANSI_SYS_installed();

    return false;
}

uint8_t DOS_GetAnsiAttr() {
    if (DOS_CON != NULL)
        return DOS_CON->GetAnsiAttr();
    return 0;
}

bool DOS_SetAnsiAttr(uint8_t attr) {
    if (DOS_CON != NULL) {
        DOS_CON->SetAnsiAttr(attr);
        return true;
    }
    return false;
}

void DOS_ClearKeyMap() {
	for(Bitu i = 0 ; i < DOS_DEVICES ; i++) {
		if(Devices[i]) {
			if(Devices[i]->IsName("CON")) {
				device_CON *con = (device_CON *)Devices[i];
				con->ClearKeyMap();
				break;
			}
		}
	}
}

void DOS_SetConKey(uint16_t src, uint16_t dst) {
	for(Bitu i = 0 ; i < DOS_DEVICES ; i++) {
		if(Devices[i]) {
			if(Devices[i]->IsName("CON")) {
				device_CON *con = (device_CON *)Devices[i];
				con->SetKeyMap(src, dst);
				break;
			}
		}
	}
}

void DOS_SetupDevices(void) {
	DOS_Device * newdev;
	DOS_CON=new device_CON(); newdev=DOS_CON;
	DOS_AddDevice(newdev);
	DOS_Device * newdev2;
	newdev2=new device_NUL();
	DOS_AddDevice(newdev2);
#if !defined(OSFREE)
	DOS_Device * newdev3;
	newdev3=new device_PRN();
	DOS_AddDevice(newdev3);
#endif
#if !defined(OSFREE)
	if (dos_clipboard_device_access) {
		DOS_Device * newdev4;
		newdev4=new device_CLIP();
		DOS_AddDevice(newdev4);
	}
#endif
}

/* PC-98 INT DC CL=0x10 AH=0x00 DL=cjar */
void PC98_INTDC_WriteChar(unsigned char b) {
    if (DOS_CON != NULL) {
        uint16_t sz = 1;

        DOS_CON->Write(&b,&sz);
    }
}

void INTDC_CL10h_AH03h(uint16_t raw) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH03h(raw);
}

void INTDC_CL10h_AH04h(void) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH04h();
}

void INTDC_CL10h_AH05h(void) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH05h();
}

void INTDC_CL10h_AH06h(uint16_t count) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH06h(count);
}

void INTDC_CL10h_AH07h(uint16_t count) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH07h(count);
}

void INTDC_CL10h_AH08h(uint16_t count) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH08h(count);
}

void INTDC_CL10h_AH09h(uint16_t count) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH09h(count);
}

void INTDC_CL10h_AH0Ah(uint16_t pattern) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH0Ah(pattern);
}

void INTDC_CL10h_AH0Bh(uint16_t pattern) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH0Bh(pattern);
}

void INTDC_CL10h_AH0Ch(uint16_t count) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH0Ch(count);
}

void INTDC_CL10h_AH0Dh(uint16_t count) {
    if (DOS_CON != NULL)
        DOS_CON->INTDC_CL10h_AH0Dh(count);
}

/* The CB_INT28 handler calls this callback then executes STI+HLT.
 * This works great when called from the CON device because on return,
 * when IRQ1 keyboard input breaks the HLT and returns to CON, this
 * keeps CPU load down. But what if you're some DOS program that
 * likes to call INT 28h a lot just to appease some multitasking OS
 * or NetWare servers? INT 28h will block until any interrupt
 * happens whether or not pending keyboard data is waiting for the
 * CON device. Usually it's the regular tick of IRQ0 that finally
 * breaks HLT, but that's only at 18.2 ticks/sec and some programs
 * like the Pacific C freeware compiler like to call INT 28h a lot
 * before processing keyboard input. So to avoid stalls in that
 * case, INT 28h will use STI+HLT only once. The CON driver will
 * set that flag every time it calls it and then set it again when
 * it completes to allow one more STI+HLT should external DOS
 * programs call INT 28h. */
bool INT28_AllowOnce = true;
Bitu INT28_HANDLER(void) {
	bool skip = false;

	if (INT28_AllowOnce) {
		INT28_AllowOnce = false;
	}
	else {
		skip = true;
	}

	if (skip) {
		/* skip STI+HLT */
		reg_ip += 2;
	}

	return CBRET_NONE;
}

Bitu INT29_HANDLER(void) {
	if (DOS_CON != NULL) {
		unsigned char b = reg_al;
		uint16_t sz = 1;

		DOS_CON->Write(&b,&sz);
	}

	return CBRET_NONE;
}

// Only these actual callback owners have covered logical state here. Names
// are not callback identity: an external driver can advertise CON or NUL.
extern bool MSCDEX_CheckpointDeviceIdentity(const DOS_Device *);
extern bool SERIAL_CheckpointDeviceIdentity(const DOS_Device *,unsigned &);
extern bool PARALLEL_CheckpointDeviceIdentity(const DOS_Device *,unsigned &);
extern bool PARALLEL_CheckpointPrinterTarget(int &);
bool DOS_CheckpointDeviceOwnerKnown(Bitu slot) {
    if(slot>=DOS_DEVICES || !Devices[slot] || !Devices[slot]->GetName() ||
       Devices[slot]->GetDeviceNumber()!=slot)return false;
    for(Bitu i=0;i<DOS_DEVICES;i++)
        if(i!=slot && Devices[i]==Devices[slot])return false;
    auto *owner=Devices[slot];
#if !defined(OSFREE)
    // PRN has no private logical state: Write selects the first installed
    // parallel owner. Its state/resources remain that owner's responsibility.
    if(typeid(*owner)==typeid(device_PRN) && !strcmp(owner->GetName(),"PRN")) {
        int target=-1;return PARALLEL_CheckpointPrinterTarget(target);
    }
#endif
#if !defined(OSFREE)
    if(owner==DOS_CheckpointClipboardOwner())return true;
    unsigned port=0;
    if(EMS_CheckpointDeviceIdentity(owner) || MSCDEX_CheckpointDeviceIdentity(owner) ||
       SERIAL_CheckpointDeviceIdentity(owner,port) ||
       PARALLEL_CheckpointDeviceIdentity(owner,port))return true;
#endif
    return (owner==DOS_CON && typeid(*owner)==typeid(device_CON) &&
            !strcmp(owner->GetName(),"CON")) ||
           (typeid(*owner)==typeid(device_NUL) && !strcmp(owner->GetName(),"NUL"));
}

// Future device opens copy base metadata from these native owners. Exact
// compatibility includes those fields, not just callback type/slot occupancy.
// This does not reconstruct native registry objects or mutate their metadata.
bool DOS_CheckpointDeviceRegistry(std::string &out,bool capture) {
    size_t at=0;
    std::string bytes;
    const auto byte=[&](uint8_t value) {
        if(capture)bytes.push_back(char(value));
        else if(at>=out.size() || static_cast<unsigned char>(out[at])!=value)return false;
        ++at;return true;
    };
    const auto word=[&](uint64_t value,unsigned count) {
        for(unsigned i=0;i<count;i++)if(!byte(uint8_t(value>>(8*i))))return false;
        return true;
    };
    for(unsigned i=0;i<4;i++)if(!byte(uint8_t("DRI7"[i])))return false;
    for(Bitu slot=0;slot<DOS_DEVICES;slot++) {
        unsigned tag=0;
        auto *owner=Devices[slot];
        if(owner) {
            if(!DOS_CheckpointDeviceOwnerKnown(slot) || owner->refCtr<0)return false;
            if(typeid(*owner)==typeid(device_CON))tag=1;
            else if(typeid(*owner)==typeid(device_NUL))tag=2;
#if !defined(OSFREE)
            else if(typeid(*owner)==typeid(device_PRN))tag=3;
            else if((tag=EMS_CheckpointDeviceIdentity(owner))!=0) {}
            else if(MSCDEX_CheckpointDeviceIdentity(owner))tag=6;
            else if(owner==DOS_CheckpointClipboardOwner())tag=16;
            else {unsigned port=0;
                if(SERIAL_CheckpointDeviceIdentity(owner,port) && port<9)tag=7+port;
                else if(PARALLEL_CheckpointDeviceIdentity(owner,port) && port<9)tag=17+port;
                else return false;
            }
#else
            else return false;
#endif
        }
        if(!byte(uint8_t(tag)))return false;
        if(owner && (!word(owner->flags,4) || !word(owner->attr,2) ||
           !word(owner->time,2) || !word(owner->date,2) ||
           !word(uint64_t(owner->refCtr),8) || !byte(owner->GetDrive())))return false;
    }
    if(!capture)return at==out.size();
    out.swap(bytes);return true;
}

// Restore logical base metadata on already-resolved native device owners. This
// deliberately does not construct/reorder registry objects. Decode ALL records
// before effects; differing native topology remains an explicit refusal.
struct DOSCheckpointRegistryStage {
    struct Record {DOS_Device *owner;uint32_t flags;uint16_t attr,time,date;
        Bits refs;uint8_t drive;};
    Record records[DOS_DEVICES]={};
    DOS_Device *owners[DOS_DEVICES]={};
    bool used=false;
    bool commit() noexcept {
        if(used)return false;used=true;
        // Objects are destination-owned; never reopen devices or decode here.
        for(unsigned i=0;i<DOS_DEVICES;++i)if(Devices[i]!=owners[i])return false;
        for(const auto &r:records)if(r.owner) {
            r.owner->flags=r.flags;r.owner->attr=r.attr;r.owner->time=r.time;
            r.owner->date=r.date;r.owner->refCtr=r.refs;r.owner->SetDrive(r.drive);
        }
        return true;
    }
};
static bool DOSCheckpointPrepareRegistry(const std::string &bytes,
                                         DOSCheckpointRegistryStage &stage) {
    DOSCheckpointRegistryStage prepared;
    std::string current;
    if(!DOS_CheckpointDeviceRegistry(current,true) || bytes.size()<4 ||
       bytes.compare(0,4,"DRI7"))return false;
    size_t at=4,live_at=4;
    const auto number=[&](unsigned n){uint64_t v=0;
        for(unsigned i=0;i<n;++i)v|=uint64_t(uint8_t(bytes[at++]))<<(8*i);return v;};
    for(unsigned i=0;i<DOS_DEVICES;++i) {
        if(at>=bytes.size() || live_at>=current.size())return false;
        prepared.owners[i]=Devices[i];
        const auto tag=uint8_t(bytes[at++]);
        if(tag!=uint8_t(current[live_at++]))return false;
        if(!tag)continue;
        if(bytes.size()-at<19 || current.size()-live_at<19)return false;
        auto &r=prepared.records[i];r.owner=Devices[i];
        r.flags=uint32_t(number(4));r.attr=uint16_t(number(2));
        r.time=uint16_t(number(2));r.date=uint16_t(number(2));
        const auto refs=number(8);
        if(refs>uint64_t(std::numeric_limits<Bits>::max()))return false;
        r.refs=Bits(refs);r.drive=uint8_t(number(1));live_at+=19;
    }
    if(at!=bytes.size() || live_at!=current.size())return false;
    stage=prepared;
    return true;
}
bool DOS_CheckpointRestoreDeviceRegistry(const std::string &bytes,bool apply) {
    DOSCheckpointRegistryStage stage;
    return DOSCheckpointPrepareRegistry(bytes,stage) && (!apply || stage.commit());
}

extern bool dos_kernel_disabled;

// Strict capture must bind the actual console owner, not a historical slot or
// an unrelated device merely advertising the same name. Observation only.
const char *DOS_CheckpointConsoleRejection() {
    if(dos_kernel_disabled)return "dos_kernel_disabled";
    if(!DOS_CON)return "dos_console_missing";
    unsigned matches=0;
    for(unsigned i=0;i<DOS_DEVICES;i++)if(Devices[i]) {
        // A missing name is not proof of an unrelated device. Refuse before
        // strcmp or serialization rather than crash during readiness query.
        if(!Devices[i]->GetName())return "dos_console_owner_mismatch";
        if(Devices[i]==DOS_CON) {
            ++matches;
            if(typeid(*Devices[i])!=typeid(device_CON) ||
               strcmp(Devices[i]->GetName(),"CON"))return "dos_console_owner_mismatch";
        } else if(!strcmp(Devices[i]->GetName(),"CON"))return "dos_console_owner_mismatch";
    }
    if(matches!=1)return "dos_console_registry_mismatch";
    if(!DOS_CON->CheckpointSelectedRoute())return "dos_console_route_unqualified";
    std::string bytes;
    return DOS_CON->CheckpointBytes(bytes) ? "" : "dos_console_logical_state_invalid";
}

// save state support
void POD_Save_DOS_Devices( std::ostream& stream )
{
    if(dos_kernel_disabled)return; // legacy disabled-kernel format has no CON bytes
    if(*DOS_CheckpointConsoleRejection()) {stream.setstate(std::ios::failbit);return;}
    DOS_CON->SaveState(stream);
}

void POD_Load_DOS_Devices( std::istream& stream )
{
    if(dos_kernel_disabled)return;
    if(*DOS_CheckpointConsoleRejection()) {stream.setstate(std::ios::failbit);return;}
    DOS_CON->LoadState(stream, false);
}

bool DOS_CheckpointCountry(std::string &bytes,bool capture,bool apply);
bool DOS_CheckpointTablePointers(std::string &bytes,const std::string &tables,bool capture,bool apply);
bool DOS_CheckpointMemoryGeometry(std::string &bytes,bool capture);
bool DOS_CheckpointCurrentMcbChain();
bool DOS_CheckpointMcbImageInfo(const uint8_t *bytes,size_t size,uint16_t info_segment,uint16_t expected_first);
// DN19 nested DOS record: LE u32 console, search, file and drive lengths, followed by
// LE u16 memory strategy, DTB2 and DMS1, then CON1, SRS1, DFH1 and DDV3 bytes. The enclosing DOS codec
// then LE u32 length, LFP1 host-side DTA patterns and fixed8-byte DSR1 routing and fixed1028-byte LFB1 bindings. The enclosing codec
// must cover all remaining owners.
// Coordinates can match the destination yet contradict other saved owners.
static bool DOS_CheckpointSdaOwners(const std::string &tables,
                                    const std::string &mscdex,
                                    const std::string &callstate) {
    if(callstate.size()!=33 || mscdex.size()!=9)return false;
    const auto word=[](const std::string &s,size_t at) {
        return unsigned(static_cast<unsigned char>(s[at])) |
            (unsigned(static_cast<unsigned char>(s[at+1]))<<8);
    };
    const unsigned segment=word(callstate,23),offset=word(callstate,25),size=word(callstate,27);
    // Check exact far bytes against saved cursor and table owners; bytes
    // before the offset do not belong to this SDA.
    if(!segment || !size ||
       !DOS_CheckpointTablesOwnBytes(tables,segment,offset,size))return false;
    const unsigned buffer=word(mscdex,5);
    if(buffer) {
        const unsigned first=segment*16u+offset,last=first+size;
        const unsigned other=buffer*16u;
        if(first<other+((2352u*2u+15u)/16u)*16u && other<last)return false;
    }
    return true;
}

// Join the native table extents with other saved owners, not merely each
// other. All records were decoded before this cross-owner check.
static bool DOS_CheckpointTableOwners(const std::string &pointers,const std::string &tables,
                                     const std::string &mscdex,const std::string &callstate) {
    if(pointers.size()!=38 || mscdex.size()!=9 || callstate.size()!=33)return false;
    const auto word=[](const std::string &s,size_t at,unsigned count) {
        uint32_t v=0;for(unsigned i=0;i<count;i++)v|=uint32_t(static_cast<unsigned char>(s[at+i]))<<(8*i);return v;
    };
    const uint64_t sda=uint64_t(word(callstate,23,2))*16u+word(callstate,25,2);
    const uint64_t sda_end=sda+word(callstate,27,2);
    const uint64_t msc=uint64_t(word(mscdex,5,2))*16u;
    const uint64_t msc_end=msc+((2352u*2u+15u)/16u)*16u;
    const unsigned offsets[]={8,12,16,20,24,32};
    const unsigned sizes[]={64,64,192,32,400,DOS_DRIVES*word(pointers,34,2)};
    for(unsigned i=0;i<6;i++) {
        const uint32_t ptr=word(pointers,offsets[i],i==5?2:4);
        if(!ptr)continue;
        const uint32_t segment=i==5?ptr:ptr>>16,offset=i==5?0:ptr&65535u;
        if(!DOS_CheckpointTablesOwnBytes(tables,segment,offset,sizes[i]))return false;
        const uint64_t first=uint64_t(segment)*16u+offset,last=first+sizes[i];
        if((first<sda_end && sda<last) || (msc && first<msc_end && msc<last))return false;
    }
    return true;
}

static bool DOS_CheckpointTerminalBindings(const DOS_CheckpointSearchState &searches,
                                            const std::string &bindings) {
    if(bindings.size()!=1028 || bindings.compare(0,4,"LFB1"))return false;
    for(unsigned i=0;i<searches.terminals;i++) {
        const auto &terminal=searches.terminal[i];
        bool virtual_owner=false;
        for(unsigned j=0;j<searches.owners;j++)
            if(searches.owner[j].drive==terminal.drive)virtual_owner=searches.owner[j].kind==2;
        // Actual virtual FindNext clears the global binding on LFN exhaustion.
        // Slot256 is ordinary DTA; selector255 is not an LFN runtime route.
        if(!virtual_owner || terminal.slot>=LFN_FILEFIND_MAX)continue;
        const size_t at=4+size_t(terminal.slot)*4;
        for(unsigned byte=0;byte<4;byte++)if(bindings[at+byte])return false;
    }
    return true;
}

bool DOS_CheckpointCaptureNested(std::string &out) {
    if(*DOS_CheckpointConsoleRejection() || !DOS_CheckpointCurrentMcbChain())return false;
    DOS_CheckpointSearchState searches{};
    if(!DOS_CheckpointExportSearches(searches))return false;
    std::string country;
    if(!DOS_CheckpointCountry(country,true,false))return false;
    std::string callstate;
    if(!DOS_CheckpointCaptureCallState(callstate))return false;
    std::string bindings;
    if(!DOS_CheckpointCaptureLfnBindings(bindings) ||
       !DOS_CheckpointTerminalBindings(searches,bindings))return false;
    std::string routing;
    if(!DOS_CheckpointCaptureSearchRouting(routing))return false;
    std::string patterns;
    if(!DOS_CheckpointCapturePatterns(patterns) || patterns.size()>UINT32_MAX)return false;
    std::string drives;
    if(!DOS_CheckpointCaptureDrives(drives) || drives.size()>UINT32_MAX)return false;
    std::string mscdex_bytes;
    if(!DOS_CheckpointCaptureMscdex(mscdex_bytes))return false;
    std::string files;
    if(!DOS_CheckpointCaptureFiles(files) || files.size()>UINT32_MAX)return false;
    std::string tables;
    if(!DOS_CheckpointCaptureTables(tables))return false;
    std::string memory_geometry;
    if(!DOS_CheckpointMemoryGeometry(memory_geometry,true))return false;
    std::string table_pointers;
    if(!DOS_CheckpointTablePointers(table_pointers,tables,true,false))return false;
    std::string console;
    std::vector<uint8_t> search;
    if(!DOS_CON->CheckpointBytes(console) || !searches.encode(search) ||
       console.size()>UINT32_MAX || search.size()>UINT32_MAX)return false;
    const uint16_t strategy=DOS_GetMemAllocStrategy();
    if(!DOS_ValidateMemAllocStrategy(strategy))return false;
    std::string bytes("DN19",4);
    auto word=[&](uint32_t v){for(unsigned i=0;i<4;i++)bytes.push_back(char((v>>(8*i))&255));};
    word(static_cast<uint32_t>(console.size()));word(static_cast<uint32_t>(search.size()));word(static_cast<uint32_t>(files.size()));word(static_cast<uint32_t>(drives.size()));
    bytes.push_back(char(strategy&255));bytes.push_back(char(strategy>>8));
    bytes.append(tables);bytes.append(mscdex_bytes);
    bytes.append(console);bytes.append(reinterpret_cast<const char*>(search.data()),search.size());
    bytes.append(files);bytes.append(drives);
    word(static_cast<uint32_t>(patterns.size()));bytes.append(patterns);bytes.append(routing);bytes.append(bindings);bytes.append(memory_geometry);bytes.append(table_pointers);bytes.append(country);bytes.append(callstate);
    if(!DOS_CheckpointTableOwners(table_pointers,tables,mscdex_bytes,callstate) ||
       !DOS_CheckpointSdaOwners(tables,mscdex_bytes,callstate) ||
       !DOS_CheckpointTablesOwnRange(tables,
          static_cast<unsigned char>(mscdex_bytes[5]) |
          (uint16_t(static_cast<unsigned char>(mscdex_bytes[6]))<<8),(2352u*2u+15u)/16u))return false;
    out.swap(bytes);return true;
}

// Stopped-lease native DOS preparation; private to this owner, not public
// readiness or a portable archive. All allocations finish before commit.
struct DOS_CheckpointNestedStage {
    device_CON *owner=nullptr;
    device_CON::CheckpointStage console_stage;
    DOS_CheckpointSearchState searches{};
    DOS_CheckpointDriveStage drive_stage;
    uint16_t strategy=0;
    std::string tables;
    std::string mscdex_bytes;
    std::string console;
    std::string files;
    std::string drives;
    std::string patterns;
    std::string routing;
    std::string bindings;
    std::string memory_geometry;
    std::string table_pointers;
    std::string country;
    std::string callstate;
};
bool DOS_CheckpointPrepareNested(const std::string &bytes,DOS_CheckpointNestedStage &stage) {
    stage.owner=nullptr;
    if(bytes.size()<1221 || bytes.compare(0,4,"DN19") ||
       *DOS_CheckpointConsoleRejection())return false;
    size_t at=4;
    auto word=[&](){uint32_t v=0;for(unsigned i=0;i<4;i++)
        v|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*i);return v;};
    const uint32_t console_size=word(),search_size=word(),file_size=word(),drive_size=word();
    // Subtraction avoids overflow on 32-bit hosts and precedes slicing.
    if(console_size>bytes.size()-1221 || search_size>bytes.size()-1221-console_size ||
       file_size>bytes.size()-1221-console_size-search_size ||
       drive_size>bytes.size()-1221-console_size-search_size-file_size)return false;
    uint16_t &strategy=stage.strategy;strategy=static_cast<unsigned char>(bytes[20]) |
        (uint16_t(static_cast<unsigned char>(bytes[21]))<<8);
    if(!DOS_ValidateMemAllocStrategy(strategy))return false;
    std::string &tables=stage.tables;tables=bytes.substr(22,32);
    if(!DOS_CheckpointInstallTables(tables,false))return false;
    std::string &mscdex_bytes=stage.mscdex_bytes;mscdex_bytes=bytes.substr(54,9);
    if(!DOS_CheckpointInstallMscdex(mscdex_bytes,false) ||
       !DOS_CheckpointTablesOwnRange(tables,
          static_cast<unsigned char>(mscdex_bytes[5]) |
          (uint16_t(static_cast<unsigned char>(mscdex_bytes[6]))<<8),(2352u*2u+15u)/16u))return false;
    std::string &console=stage.console;console=bytes.substr(63,console_size);
    auto &searches=stage.searches;searches={};
    if(!DOS_CheckpointSearchState::decode(
          reinterpret_cast<const uint8_t*>(bytes.data()+63+console_size),search_size,searches) ||
       !DOS_CON->CheckpointInstall(console,false) ||
       !DOS_CheckpointImportSearches(searches,false))return false;
    std::string &files=stage.files;files=bytes.substr(63+console_size+search_size,file_size);
    if(!DOS_CheckpointInstallFiles(files,false))return false;
    std::string &drives=stage.drives;drives=bytes.substr(63+console_size+search_size+file_size,drive_size);
    auto &drive_stage=stage.drive_stage;
    if(!DOS_CheckpointPrepareDrives(drives,searches,drive_stage))return false;
    at=63+size_t(console_size)+search_size+file_size+drive_size;
    const uint32_t pattern_size=word();
    if(pattern_size!=bytes.size()-at-1154)return false;
    std::string &patterns=stage.patterns;patterns=bytes.substr(at,pattern_size);
    if(!DOS_CheckpointInstallPatterns(patterns,false))return false;
    std::string &routing=stage.routing;routing=bytes.substr(at+pattern_size,8);
    if(!DOS_CheckpointInstallSearchRouting(routing,false))return false;
    std::string &bindings=stage.bindings;bindings=bytes.substr(at+pattern_size+8,1028);
    if(!DOS_CheckpointInstallLfnBindings(bindings,false) ||
       !DOS_CheckpointTerminalBindings(searches,bindings))return false;
    std::string &memory_geometry=stage.memory_geometry;memory_geometry=bytes.substr(bytes.size()-118,12);
    if(!DOS_CheckpointMemoryGeometry(memory_geometry,false))return false;
    std::string &table_pointers=stage.table_pointers;table_pointers=bytes.substr(bytes.size()-106,38);
    if(!DOS_CheckpointTablePointers(table_pointers,tables,false,false))return false;
    std::string &country=stage.country;country=bytes.substr(bytes.size()-68,35);
    if(!DOS_CheckpointCountry(country,false,false))return false;
    std::string &callstate=stage.callstate;callstate=bytes.substr(bytes.size()-33,33);
    if(!DOS_CheckpointTableOwners(table_pointers,tables,mscdex_bytes,callstate) ||
       !DOS_CheckpointInstallCallState(callstate,false) ||
       !DOS_CheckpointSdaOwners(tables,mscdex_bytes,callstate))return false;
    if(!DOS_CON->CheckpointPrepare(console,stage.console_stage))return false;
    stage.owner=DOS_CON;return true;
}
bool DOS_CheckpointCommitNested(DOS_CheckpointNestedStage &stage) {
    auto *owner=stage.owner;stage.owner=nullptr;
    if(!owner || owner!=DOS_CON)return false;
    auto &console_stage=stage.console_stage;
    auto &searches=stage.searches;auto &drive_stage=stage.drive_stage;
    auto &tables=stage.tables;
    auto &mscdex_bytes=stage.mscdex_bytes;
    auto &files=stage.files;
    auto &patterns=stage.patterns;
    auto &routing=stage.routing;
    auto &bindings=stage.bindings;
    auto &memory_geometry=stage.memory_geometry;
    auto &table_pointers=stage.table_pointers;
    auto &country=stage.country;
    auto &callstate=stage.callstate;
    const auto strategy=stage.strategy;
    // No guest execution between prepared admission and commit.
    // A violated internal invariant after effect is NOT a no-effect refusal.
    if(!DOS_CON->CheckpointCommit(console_stage))
        throw std::logic_error("console changed after nested DOS preflight");
    if(!DOS_CheckpointImportSearches(searches,true))
        throw std::logic_error("search owners changed after nested DOS preflight");
    DOS_CheckpointCommitDrives(drive_stage);
    if(!DOS_CheckpointInstallMscdex(mscdex_bytes,true))
        throw std::logic_error("MSCDEX changed after nested DOS preflight");
    if(!DOS_CheckpointInstallFiles(files,true))
        throw std::logic_error("file graph changed after nested DOS preflight");
    if(!DOS_CheckpointTablePointers(table_pointers,tables,false,true))
        throw std::logic_error("table pointer owners changed after nested DOS preflight");
    if(!DOS_CheckpointCountry(country,false,true))
        throw std::logic_error("country owner changed after nested DOS preflight");
    if(!DOS_CheckpointInstallTables(tables,true))
        throw std::logic_error("tables changed after nested DOS preflight");
    if(!DOS_CheckpointInstallPatterns(patterns,true))
        throw std::logic_error("LFN patterns changed after nested DOS preflight");
    if(!DOS_CheckpointInstallSearchRouting(routing,true))
        throw std::logic_error("search routing changed after nested DOS preflight");
    if(!DOS_CheckpointInstallLfnBindings(bindings,true))
        throw std::logic_error("LFN bindings changed after nested DOS preflight");
    if(!DOS_CheckpointInstallCallState(callstate,true))
        throw std::logic_error("DOS call state changed after nested preflight");
    if(!DOS_SetMemAllocStrategy(strategy))
        throw std::logic_error("memory strategy changed after nested DOS preflight");
    return true;
}

bool DOS_CheckpointInstallNested(const std::string &bytes,bool apply) {
    DOS_CheckpointNestedStage stage;
    return DOS_CheckpointPrepareNested(bytes,stage) && (!apply || DOS_CheckpointCommitNested(stage));
}

// Join decoded DOS nested bytes with their immutable physical RAM image before
// any restore effects. The archive/RAM layout decoder remains the caller's
// responsibility; this entry never uses current guest bytes as saved evidence.
bool DOS_CheckpointPreflightImage(const std::string &nested,const uint8_t *ram,size_t size,uint16_t info_segment) {
    if(!ram || size>0x100000u || !DOS_CheckpointInstallNested(nested,false))return false;
    const size_t call=nested.size()-33;
    const auto word=[&](size_t at) {
        return uint32_t(static_cast<unsigned char>(nested[call+at])) |
            (uint32_t(static_cast<unsigned char>(nested[call+at+1]))<<8);
    };
    const uint16_t first=static_cast<uint16_t>(word(20));
    if(!DOS_CheckpointMcbImageInfo(ram,size,info_segment,first))return false;
    // The info-block's guest first-DPB pointer and native DOS table record
    // describe the same owner. Compare physical addresses (far aliases are
    // legitimate), never the destination's current allocation.
    const size_t dpb_at=size_t(info_segment)*16u+offsetof(DOS_InfoBlock::sDIB,firstDPB);
    if(dpb_at>size || 4u>size-dpb_at)return false;
    uint32_t guest_dpb=0;for(unsigned i=0;i<4;i++)guest_dpb|=uint32_t(ram[dpb_at+i])<<(8*i);
    const size_t pointers=nested.size()-106; // DTP1 before country35 and DCS6-33
    const auto pointer=[&](size_t offset) {
        uint32_t value=0;for(unsigned i=0;i<4;i++)
            value|=uint32_t(static_cast<unsigned char>(nested[pointers+offset+i]))<<(8*i);
        return value;
    };
    const auto present=[&](uint32_t far_pointer,size_t span) {
        const size_t at=size_t(far_pointer>>16)*16u+(far_pointer&65535u);
        return at<=size && span<=size-at;
    };
    // Native table geometry can be valid while a truncated RAM image omits
    // the bytes it designates. Join every actual table extent with this image.
    const uint32_t table_sizes[]={64,64,192,32,400};
    for(unsigned i=0;i<5;i++) {
        const uint32_t ptr=pointer(8+4*i);
        if(ptr && !present(ptr,table_sizes[i]))return false;
    }
    const uint32_t native_dpb=static_cast<unsigned char>(nested[pointers+32]) |
        (uint32_t(static_cast<unsigned char>(nested[pointers+33]))<<8);
    if(uint64_t(guest_dpb>>16)*16u+(guest_dpb&65535u)!=uint64_t(native_dpb)*16u)return false;
    const unsigned stride=static_cast<unsigned char>(nested[pointers+34]) |
        (unsigned(static_cast<unsigned char>(nested[pointers+35]))<<8);
    if(!present(native_dpb<<16,size_t(DOS_DRIVES)*stride))return false;

    const size_t sda=size_t(word(23))*16u+word(25),span=word(27);
    if(sda>size || span>size-sda || span<0x17)return false;
    // DOS_SetDefaultDrive updates both native and SDA drive; they must agree.
    if(ram[sda+0x16]!=static_cast<unsigned char>(nested[call+22]))return false;
    const uint32_t psp=uint32_t(ram[sda+0x10])|(uint32_t(ram[sda+0x11])<<8);
    uint32_t dta=0;for(unsigned i=0;i<4;i++)dta|=uint32_t(ram[sda+0x0c+i])<<(8*i);
    const size_t dta_phys=size_t(dta>>16)*16u+(dta&65535u);
    const size_t psp_phys=size_t(psp)*16u;
    // Structural accessible spans only: PSP ownership/signature and DTA search
    // meaning are separate obligations, not inferred from these bounds.
    if(!psp || psp_phys>size || 256u>size-psp_phys ||
       dta_phys>size || 43u>size-dta_phys)return false;
    // DOS_PSP::{Get,Set}FileHandle and FindFreeFileEntry use max_files
    // (PSP:32h) and file_table (PSP:34h), not necessarily the inline20 bytes.
    // The PSP span alone therefore cannot establish accessible handle storage.
    const unsigned max_files=unsigned(ram[psp_phys+0x32]) |
        (unsigned(ram[psp_phys+0x33])<<8);
    uint32_t file_table=0;for(unsigned i=0;i<4;i++)
        file_table|=uint32_t(ram[psp_phys+0x34+i])<<(8*i);
    if(max_files && !present(file_table,max_files))return false;
    const auto length=[&](size_t at) {
        uint32_t value=0;for(unsigned i=0;i<4;i++)
            value|=uint32_t(static_cast<unsigned char>(nested[at+i]))<<(8*i);
        return value;
    };
    // InstallNested's completed decode established these lengths and DFH1
    // framing. Join saved PSP bytes to saved descriptors, not current RAM.
    const size_t files_at=63u+size_t(length(4))+size_t(length(8));
    const size_t handles_at=size_t(file_table>>16)*16u+(file_table&65535u);
    if(!DOS_CheckpointFileSelectors(nested.substr(files_at,length(12)),
          max_files?ram+handles_at:nullptr,max_files))return false;


    return true;
}

// Archive coordinator adapter: consume the memory owner's completed frame,
// never legacy Memory POD or current RAM as a substitute for saved bytes.
bool DOS_CheckpointPreflightRamFrame(const std::string &nested,const std::string &frame,uint16_t info_segment) {
    const uint8_t *ram=nullptr;size_t size=0;
    if(!MEM_CheckpointDecodeRam(frame,ram,size))return false;
    return DOS_CheckpointPreflightImage(nested,ram,std::min(size,size_t(0x100000u)),info_segment);
}

// Joined archive-consumer admission. Invalidate a previous preparation before
// any nested DOS parsing/allocation can fail. Saved DOS coordinates and Memory
// preparation consume the same immutable RAM argument, never live guest bytes.
bool DOS_CheckpointPrepareMemory(const std::string &nested,uint16_t info_segment,
        const std::string &ram,const std::string &a20,const std::string &allocator,
        const std::string &handlers,const std::string &lfb,MEM_CheckpointStage &stage) {
    stage.Discard();
    // Restoring saved RAM does not relocate the native DOS_InfoBlock object.
    // GetPointer exposes its segment plus the fixed firstDPB offset. Require
    // that exact native coordinate before trusting saved info-root validation.
    const uint32_t native_info=dos_infoblock.GetPointer();
    if(uint16_t(native_info>>16)!=info_segment ||
       uint16_t(native_info)!=offsetof(DOS_InfoBlock::sDIB,firstDPB))return false;
    if(!DOS_CheckpointPreflightRamFrame(nested,ram,info_segment))return false;
    return MEM_CheckpointPrepare(ram,a20,allocator,handlers,lfb,stage);
}

// Synchronous stopped-lease consumer: prepare BOTH owners before the first
// write. No public admission/session semantics or readiness qualification here.
bool DOS_CheckpointRestoreMemory(const std::string &nested,uint16_t info_segment,
        const std::string &ram,const std::string &a20,const std::string &allocator,
        const std::string &handlers,const std::string &lfb) {
    DOS_CheckpointNestedStage dos_stage;
    MEM_CheckpointStage memory_stage;
    if(!DOS_CheckpointPrepareMemory(nested,info_segment,ram,a20,allocator,handlers,lfb,memory_stage) ||
       !DOS_CheckpointPrepareNested(nested,dos_stage))return false;
    // All allocations and native DOS checks precede Memory effects. Caller must
    // keep the lease: no guest execution or external callback can intervene.
    if(!MEM_CheckpointCommit(memory_stage))return false;
    if(!DOS_CheckpointCommitNested(dos_stage))
        throw std::logic_error("DOS owner lost after joined Memory commit");
    return true;
}

bool DOS_CheckpointCaptureVirtualInventory(std::string &out);
bool DOS_CheckpointMatchVirtualInventory(const std::string &bytes);
bool DOS_CheckpointCaptureGlobals(std::string &out);
bool DOS_CheckpointInstallGlobals(const std::string &bytes,bool apply);

// One logical captured payload binds DOS coordinates and completed component
// bytes. This codec is internal; it does not assert profile qualification.
static bool DOS_CheckpointDecodeMemory(const std::string &bytes,uint16_t &info,
                                      std::string (&parts)[11],
                                      const uint8_t **borrowed_ram=nullptr,size_t *ram_size=nullptr) {
    if(bytes.size()<50 || bytes.compare(0,4,"DMJH"))return false;
    const auto byte=[&](size_t at){return static_cast<unsigned char>(bytes[at]);};
    const uint16_t saved_info=uint16_t(byte(4)|(unsigned(byte(5))<<8));
    size_t at=50;
    uint32_t lengths[11];
    // Validate the complete envelope before any allocation: a malformed late
    // length must not become an OOM exception after copying earlier payloads.
    for(unsigned part=0;part<11;part++) {
        uint32_t length=0;for(unsigned i=0;i<4;i++)length|=uint32_t(byte(6+part*4+i))<<(8*i);
        if(length>bytes.size()-at)return false;
        lengths[part]=length;at+=length;
    }
    if(at!=bytes.size())return false;
    const uint8_t *ram=nullptr;size_t size=0;
    if(borrowed_ram) {
        if(!ram_size || lengths[1]<12)return false;
        const size_t start=50+lengths[0];
        if(bytes.compare(start,4,"RAM1"))return false;
        uint64_t length=0;for(unsigned i=0;i<8;i++)
            length|=uint64_t(byte(start+4+i))<<(8*i);
        if(!length || length%4096u || length!=lengths[1]-12u)return false;
        ram=reinterpret_cast<const uint8_t*>(bytes.data()+start+12);size=size_t(length);
    }
    std::string decoded[11];at=50;
    for(unsigned part=0;part<11;part++) {
        if(part!=1 || !borrowed_ram)decoded[part]=bytes.substr(at,lengths[part]);
        at+=lengths[part];
    }
    if(borrowed_ram){*borrowed_ram=ram;*ram_size=size;}
    for(unsigned part=0;part<11;part++)parts[part].swap(decoded[part]);
    info=saved_info;return true;
}
// Archive coherence is independent of native destination compatibility. Both
// individually valid records can disagree and must not be installed in sequence.
bool DOS_CheckpointMatchMemoryBytes(const std::string &dos_bytes,const std::string &memory_bytes) {
    uint16_t info=0;std::string parts[11];const uint8_t *ram=nullptr;size_t size=0;
    return DOS_CheckpointDecodeMemory(dos_bytes,info,parts,&ram,&size) &&
        MEM_CheckpointMatchRamBytes(memory_bytes,ram,size,parts[2],parts[3],parts[4],parts[5],parts[6]);
}
static bool DOS_CheckpointGlobalOwners(const std::string &,const std::string &);
// Compare the existing DOS-owned DMG1 slot, never recapture destination RAM or
// create a second geometry installer. Complete payload validators remain required.
bool DOS_CheckpointMatchGeometryBytes(const std::string &bytes,const std::string &geometry) {
    uint16_t info=0;std::string parts[11];const uint8_t *ram=nullptr;size_t size=0;
    return geometry.size()==12 && geometry.compare(0,4,"DMG1")==0 &&
        DOS_CheckpointDecodeMemory(bytes,info,parts,&ram,&size) &&
        parts[0].size()>=1221 && parts[0].compare(0,4,"DN19")==0 &&
        parts[0].compare(parts[0].size()-118,12,geometry)==0;
}

// Saved-registry coherence, independent of destination slot ordering. Native
// DOS registry admission/installation remains the DOS owner's responsibility.
bool DOS_CheckpointMatchEMSDeviceBytes(const std::string &bytes,unsigned expected) {
    if(expected!=0 && expected!=4 && expected!=5)return false;
    uint16_t info=0;std::string parts[11];
    if(!DOS_CheckpointDecodeMemory(bytes,info,parts))return false;
    const auto &registry=parts[9];
    if(registry.size()<4 || registry.compare(0,4,"DRI7"))return false;
    size_t at=4;unsigned found=0;
    for(unsigned slot=0;slot<DOS_DEVICES;++slot) {
        if(at==registry.size())return false;
        const unsigned tag=static_cast<unsigned char>(registry[at++]);
        if(tag>25)return false;
        if(tag==4 || tag==5){if(found || tag!=expected)return false;found=tag;}
        if(tag) {
            if(registry.size()-at<19)return false;
            at+=19;
        }
    }
    return at==registry.size() && found==expected;
}

bool DOS_CheckpointCaptureMemory(uint16_t info_segment,std::string &out) {
    std::string parts[11];
    if(!DOS_CheckpointCaptureNested(parts[0]) || !MEM_CheckpointCaptureRam(parts[1]) ||
       !MEM_CheckpointCaptureA20(parts[2]) || !MEM_CheckpointCaptureAllocator(parts[3]) ||
       !MEM_CheckpointCaptureHandlers(parts[4]) || !MEM_CheckpointCaptureLfb(parts[5]) || !MEM_CheckpointCaptureRouting(parts[6]) ||
       !DOS_CheckpointCaptureGlobals(parts[7]) || !DOS_CheckpointCaptureVirtualInventory(parts[8]) || !DOS_CheckpointDeviceRegistry(parts[9],true) || !DOS_CheckpointMultiplex(parts[10],true))return false;
    if(!DOS_CheckpointGlobalOwners(parts[0],parts[7]))return false;
    MEM_CheckpointStage validation;
    DOS_CheckpointNestedStage dos_validation;
    // Capture may publish only bytes accepted by both actual restore owners.
    // Nested export alone does not exercise retained drive/console preparation.
    if(!DOS_CheckpointPrepareMemory(parts[0],info_segment,parts[1],parts[2],parts[3],parts[4],parts[5],validation) ||
       !DOS_CheckpointPrepareNested(parts[0],dos_validation))return false;
    std::string bytes("DMJH",4);
    bytes.push_back(char(info_segment));bytes.push_back(char(info_segment>>8));
    for(const auto &part:parts) {
        if(part.size()>UINT32_MAX)return false;
        for(unsigned i=0;i<4;i++)bytes.push_back(char(uint32_t(part.size())>>(8*i)));
    }
    for(const auto &part:parts)bytes.append(part);
    out.swap(bytes);return true;
}
// DCP packet bytes belong to the captured DOS table allocator, never a
// destination-RAM substitute. Native coordinates are matched by DGL2.
static bool DOS_CheckpointGlobalOwners(const std::string &nested,const std::string &globals) {
    if(nested.size()<1221 || globals.size()<21)return false;
    const auto word=[](const std::string &s,size_t at,unsigned count) {
        uint32_t v=0;for(unsigned i=0;i<count;i++)
            v|=uint32_t(static_cast<unsigned char>(s[at+i]))<<(8*i);
        return v;
    };
    const uint32_t dcp=word(globals,12,2),first=dcp*16u;
    const uint32_t size=word(globals,14,1)*16u,last=first+size;
    if(!DOS_CheckpointTablesOwnBytes(nested.substr(22,32),dcp,0,size))return false;
    const auto overlaps=[&](uint32_t start,uint32_t length) {
        return first<uint64_t(start)+length && start<last;
    };
    const size_t call=nested.size()-33,pointers=nested.size()-106;
    if(overlaps(word(nested,call+23,2)*16u+word(nested,call+25,2),word(nested,call+27,2)) ||
       overlaps(word(nested,55,2)*16u,((2352u*2u+15u)/16u)*16u))return false;
    // DCP is a separate DOS_GetMemory allocation, not merely any bytes inside
    // the broad table allocator. Do not admit a packet alias of another owner.
    const unsigned offsets[]={8,12,16,20,24,32};
    const unsigned sizes[]={64,64,192,32,400,DOS_DRIVES*word(nested,pointers+34,2)};
    for(unsigned i=0;i<6;i++) {
        const uint32_t ptr=word(nested,pointers+offsets[i],i==5?2:4);
        if(!ptr)continue;
        const uint32_t start=i==5?ptr*16u:(ptr>>16)*16u+(ptr&65535u);
        if(overlaps(start,sizes[i]))return false;
    }
    return true;
}
// Production Component validation uses the very same saved bytes, routing,
// globals and both owner preparations as restore, but never commits effects.
// This is structural/native compatibility, not whole-profile readiness.
bool DOS_CheckpointValidateMemoryBytes(const std::string &bytes) {
    DOS_CheckpointMultiplexStage multiplex_stage;
    uint16_t info=0;std::string parts[11];const uint8_t *ram=nullptr;size_t size=0;
    if(!DOS_CheckpointDecodeMemory(bytes,info,parts,&ram,&size) || !MEM_CheckpointMatchRouting(parts[6]) ||
       !DOS_CheckpointInstallGlobals(parts[7],false) || !DOS_CheckpointMatchVirtualInventory(parts[8]) || !DOS_CheckpointRestoreDeviceRegistry(parts[9],false) || !DOS_CheckpointPrepareMultiplex(parts[10],multiplex_stage) ||
       !DOS_CheckpointGlobalOwners(parts[0],parts[7]))return false;
    DOS_CheckpointNestedStage dos_stage;
    MEM_CheckpointStage memory_stage;
    const auto native_info=dos_infoblock.GetPointer();
    return uint16_t(native_info>>16)==info &&
           uint16_t(native_info)==offsetof(DOS_InfoBlock::sDIB,firstDPB) &&
           DOS_CheckpointPreflightImage(parts[0],ram,std::min(size,size_t(0x100000u)),info) &&
           MEM_CheckpointPrepareBorrowed(ram,size,parts[2],parts[3],parts[4],parts[5],memory_stage) &&
           DOS_CheckpointPrepareNested(parts[0],dos_stage);
}
bool DOS_CheckpointRestoreMemoryBytes(const std::string &bytes) {
    DOS_CheckpointMultiplexStage multiplex_stage;
    uint16_t info=0;std::string parts[11];
    if(!DOS_CheckpointDecodeMemory(bytes,info,parts) || !MEM_CheckpointMatchRouting(parts[6]) ||
       !DOS_CheckpointInstallGlobals(parts[7],false) || !DOS_CheckpointMatchVirtualInventory(parts[8]) || !DOS_CheckpointRestoreDeviceRegistry(parts[9],false) || !DOS_CheckpointPrepareMultiplex(parts[10],multiplex_stage) ||
       !DOS_CheckpointGlobalOwners(parts[0],parts[7]))return false;
    if(!DOS_CheckpointRestoreMemory(parts[0],info,parts[1],parts[2],parts[3],parts[4],parts[5]))return false;
    // Same stopped lease, no yield or allocating operation since preflight.
    if(!DOS_CheckpointRestoreDeviceRegistry(parts[9],true) ||
       !DOS_CheckpointCommitMultiplex(multiplex_stage) || !DOS_CheckpointInstallGlobals(parts[7],true))
        throw std::logic_error("DOS globals changed after joined restore");
    return true;
}

// Strict archive plan: Memory is the sole RAM/mapping installer. This DOS
// adapter consumes the already-installed Memory state, never replays it.
// The synchronous joined helper above remains for its existing bounded users.
std::unique_ptr<SaveState::FileInstallStage>
DOS_CheckpointPrepareOwnersBytes(const std::string &bytes) {
    struct Stage final : SaveState::FileInstallStage {
        std::string saved,parts[11];
        const uint8_t *ram=nullptr;size_t ram_size=0;
        DOS_CheckpointMultiplexStage multiplex;
        DOS_CheckpointNestedStage nested;
        DOSCheckpointRegistryStage registry;
        bool used=false;
        bool commit() override {
            if(used)return false;used=true;
            // Memory is the sole installer. Crosscheck against its just-committed
            // bytes; never prepare/reinstall its graph after mutation begins.
            if(!MEM_CheckpointMatchesInstalledRam(ram,ram_size,parts[2],parts[3],parts[4],parts[5],parts[6]))return false;
            if(!DOS_CheckpointCommitNested(nested))return false;
            if(!registry.commit() ||
               !DOS_CheckpointCommitMultiplex(multiplex) || !DOS_CheckpointInstallGlobals(parts[7],true))
                throw std::logic_error("DOS globals changed after strict owner commit");
            return true;
        }
    };
    std::unique_ptr<Stage> stage(new Stage);stage->saved=bytes;
    uint16_t info=0;auto &parts=stage->parts;
    if(!DOS_CheckpointDecodeMemory(stage->saved,info,parts,&stage->ram,&stage->ram_size) ||
       !MEM_CheckpointMatchRouting(parts[6]) || !DOS_CheckpointInstallGlobals(parts[7],false) ||
       !DOS_CheckpointMatchVirtualInventory(parts[8]) ||
       !DOSCheckpointPrepareRegistry(parts[9],stage->registry) || !DOS_CheckpointPrepareMultiplex(parts[10],stage->multiplex) ||
       !DOS_CheckpointGlobalOwners(parts[0],parts[7]))return {};
    const auto native_info=dos_infoblock.GetPointer();
    if(uint16_t(native_info>>16)!=info ||
       uint16_t(native_info)!=offsetof(DOS_InfoBlock::sDIB,firstDPB) ||
       !DOS_CheckpointPreflightImage(parts[0],stage->ram,std::min(stage->ram_size,size_t(0x100000u)),info) ||
       !DOS_CheckpointPrepareNested(parts[0],stage->nested))return {};
    return std::unique_ptr<SaveState::FileInstallStage>(stage.release());
}
bool DOS_CheckpointRestoreOwnersBytes(const std::string &bytes) {
    auto stage=DOS_CheckpointPrepareOwnersBytes(bytes);
    return stage && stage->commit();
}
