#ifndef DOSBOX_VGA_TIMING_RECONSTRUCTION_H
#define DOSBOX_VGA_TIMING_RECONSTRUCTION_H
// Effect-free derived timing reconstruction shared with ordinary mode setup.
// Inputs are resolved timing counts/clock, not necessarily current CRTC bytes:
// pending resize can leave effective timing behind newly written registers.
// Does not touch raster epochs, counters, events, registers or backend resources.
template<class Delay,class Count>
void VGA_ReconstructScanTiming(Delay &delay,double clock,Count htotal,
    Count hbstart,Count hbend,Count hrstart,Count hrend,
    Count vbstart,Count vbend,Count vrstart,Count vrend) {
    delay.htotal=htotal*1000.0/clock;
    delay.hblkstart=hbstart*1000.0/clock;
    delay.hblkend=hbend*1000.0/clock;
    delay.hrstart=hrstart*1000.0/clock;
    delay.hrend=hrend*1000.0/clock;
    delay.vblkstart=vbstart*delay.htotal;
    delay.vblkend=vbend*delay.htotal;
    delay.vrstart=vrstart*delay.htotal;
    delay.vrend=vrend*delay.htotal;
}
#endif
