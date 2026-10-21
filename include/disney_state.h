#ifndef DOSBOX_DISNEY_STATE_H
#define DOSBOX_DISNEY_STATE_H
#include <string>
// Active-device record only. Absent device/profile and parallel-port allocation
// are enclosing-owner obligations, not inferred from stale channel pointers.
bool DISNEY_FileRecord(std::string &bytes, bool install, bool encode);
#endif
