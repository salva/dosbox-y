/* GPL-2.0-or-later. Logical VGA register bank, not a whole video snapshot.
 * Derived memory/font/render handlers must be rebuilt by the aggregate owner. */
#ifndef DOSBOX_VGA_REGISTER_RECORD_H
#define DOSBOX_VGA_REGISTER_RECORD_H
#include <string>
#include "vga_aperture_context.h"
void VGA_RebuildRegisterMemoryCaches();
bool VGA_RegisterLogicalBytes(std::string &bytes,bool install,bool encode);
// Destination backing geometry must match; does not install raster or handlers.
bool VGA_PlanarBackingLogicalBytes(std::string &bytes,bool install,bool encode);
// Partial stopped-owner composition; geometry must already be established.
bool VGA_PlanarJoinedLogicalBytes(std::string &bytes,bool install,bool encode);
// Ordered installation: source BIOS/configuration context must be admitted by
// the machine owner first. False after mutation requires fatal disposal.
bool VGA_InstallJoinedLogicalVideo(std::string &bytes,const VGA_ApertureContext &source);
#endif
