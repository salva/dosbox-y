#ifndef DOSBOX_VGA_SCAN_POLICY_H
#define DOSBOX_VGA_SCAN_POLICY_H
#include "dosbox.h"
// Resolved policy at setup. Scaler compatibility is supplied by the caller;
// this calculation neither queries nor mutates backend resources.
struct VGA_ScanPolicy {bool doublescan;bool halve_height;};
inline VGA_ScanPolicy VGA_ResolveScanPolicy(bool requested,bool scaler_compatible,
                                          Bitu rows,bool allow_height_halving) {
    const bool enabled=requested && scaler_compatible;
    const bool halve=!enabled && (rows & 1)==0 && allow_height_halving;
    return {enabled || !halve,halve};
}
#endif
