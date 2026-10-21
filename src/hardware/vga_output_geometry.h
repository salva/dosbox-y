#ifndef DOSBOX_VGA_OUTPUT_GEOMETRY_H
#define DOSBOX_VGA_OUTPUT_GEOMETRY_H
#include "dosbox.h"
#include "vga.h"
// Resolved geometry inputs at setup, not necessarily current raw registers.
// This pure calculation performs no setup, event delivery or backend operations.
struct VGA_OutputRatioInputs {
    MachineType model=MCH_VGA;
    unsigned misc_output=0;
    bool svga=false,aspect=false;
    Bitu width=0,height=0,dar_width=0,dar_height=0;
    VGAModes mode=M_TEXT;
};
struct VGA_OutputRatios {double screen,scanfield,scan,vertical;};
inline VGA_OutputRatios VGA_ReconstructOutputRatios(const VGA_OutputRatioInputs &input,
    Bitu width,Bitu height,Bitu hdend,Bitu htotal,Bitu hrstart,Bitu hrend,
    Bitu vdend,Bitu vtotal,Bitu vrstart,Bitu vrend) {
	double vratio = ((double)width)/(double)height; // ratio if pixels were square

	// the picture ratio factor
	double scanratio = ((double)hdend/(double)(htotal-(hrend-hrstart))) / ((double)vdend/(double)(vtotal-(vrend-vrstart)));

	double scanfield_ratio = 4.0/3.0;

	switch(input.model) {
		case MCH_CGA:
		case MCH_MCGA:
		case MCH_PCJR:
		case MCH_TANDY:
		case MCH_OLIVETTI:
			scanfield_ratio = 1.382;
			break;
		case MCH_3270PC:
			scanfield_ratio = (input.mode == M_CGA2 || input.mode == M_CGA4) ? 1.535 : 1.382;
			break;
		case MCH_MDA:
		case MCH_HERC:
			scanfield_ratio = 1.535;
			break;
		case MCH_EGA:
			switch (input.misc_output >> 6) {
				case 0: // 200 lines:
					scanfield_ratio = 1.085; // DOSBugs
					//scanfield_ratio = 1.375; // IBM EGA BIOS
					break;
				case 2: // 350 lines
					// TODO monitors seem to display this with a bit of black borders on top and bottom
					scanfield_ratio = 1.45;
					break;
				default:
					// other cases are undefined for EGA - scale them to 4:3
					scanfield_ratio = (4.0/3.0) / scanratio;
					break;
			}
			break;
		case MCH_PC98:
			/* NTS: According to Spaztron64 PC-98 monitors have a 16:10 aspect ratio, not a 4:3 aspect ratio.
			 *      [https://github.com/joncampbell123/dosbox-x/issues/3032] */
			if (height >= 480)
				scanfield_ratio = (4.0/3.0) / scanratio;
			else
				scanfield_ratio = (16.0/10.0) / scanratio;
			break;

		default: // VGA
			switch (input.misc_output >> 6) {
				case 0: // VESA: "OTHER" scanline amount
					scanfield_ratio = (4.0/3.0) / scanratio;
					break;
				case 1: // 400 lines
					scanfield_ratio = 1.312;
					break;
				case 2: // 350 lines
					scanfield_ratio = 1.249;
					break;
				case 3: // 480 lines
					scanfield_ratio = 1.345;
					break;
			}
			break;
	}

	// calculate screen ratio
	double screenratio = scanratio * scanfield_ratio;

	// unless DOSBox IG says otherwise, pixels are always square.
	// the 16:9 HD VESA modes are impossible to display properly otherwise.
	if (input.svga) {
		screenratio = (double)input.width / (double)input.height;

		if (input.dar_width != 0 || input.dar_height != 0)
			screenratio = (double)input.dar_width / (double)input.dar_height;
	}
	// override screenratio for certain cases:
	else if (!(input.model==MCH_PC98)) {
		if (vratio == 1.6) screenratio = 4.0 / 3.0;
		else if (vratio == 0.8) screenratio = 4.0 / 3.0;
		else if (vratio == 3.2) screenratio = 4.0 / 3.0;
		else if (vratio == (4.0/3.0)) screenratio = 4.0 / 3.0;
		else if (vratio == (2.0/3.0)) screenratio = 4.0 / 3.0;
		else if ((width >= 800)&&(height>=600)) screenratio = 4.0 / 3.0;
		else if (input.aspect) screenratio = 4.0 / 3.0;
	}

    (void)vrstart;(void)vrend;
    return {screenratio,scanfield_ratio,scanratio,vratio};
}
#endif
