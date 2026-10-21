/* GPL-2.0-or-later. Logical sequencer latches; derived mappings reconstructed
 * by the aggregate VGA installer. No I/O writes, ticks or callback replay. */
#ifndef DOSBOX_VGA_SEQ_RECORD_H
#define DOSBOX_VGA_SEQ_RECORD_H
#include <string>
// Requires established destination planar geometry/backing; no allocation or ticks.
void VGA_RebuildSequencerFontBindings();
void VGA_RebuildOddEvenPolicy();
bool VGA_SeqLogicalBytes(std::string &bytes,bool install,bool encode);
#endif
