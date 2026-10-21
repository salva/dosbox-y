#ifndef DOSBOX_MPU_STATE_H
#define DOSBOX_MPU_STATE_H
#include <string>
#include "dosbox.h"
// Observational capture / staged preflight / no-I/O install. Not a declaration
// of host MIDI, PIC-event or enclosing Mixer profile qualification.
bool MPU401_FileRecord(std::string &bytes, bool install, bool encode);
bool MPU401_DescribeFileMachine(SaveState::FileMachineDescription &description);
#endif
