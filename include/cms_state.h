#ifndef DOSBOX_CMS_STATE_H
#define DOSBOX_CMS_STATE_H
#include <string>
// Active CMS device/channel continuation only; lifecycle and guest I/O route
// qualification remain enclosing-owner obligations.
bool CMS_LogicalBytes(std::string &bytes, bool install, bool encode);
bool CMS_FileRecord(std::string &bytes, bool install, bool encode);
#endif
