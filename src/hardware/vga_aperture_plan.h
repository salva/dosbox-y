#ifndef DOSBOX_VGA_APERTURE_PLAN_H
#define DOSBOX_VGA_APERTURE_PLAN_H
#include <cassert>
// Ordered, allocation-free native aperture plan. S3 MMIO overlay, banks,
// machine-specific routes and TLB handling remain in VGA_SetupHandlers.
enum class VGA_ApertureRoute { Selected, Empty, Ram };
struct VGA_ApertureOperation { unsigned page,count; VGA_ApertureRoute route; };
struct VGA_AperturePlan {
    unsigned base=0,mask=0,count=0;
    VGA_ApertureOperation operations[3]{};
};
inline VGA_AperturePlan VGA_PlanAperture(bool force_a000,unsigned miscellaneous,
    unsigned card,unsigned memory_mask,bool extended_mode,unsigned window_size,
    bool window_literal,bool fill_ram) {
    VGA_AperturePlan plan;
    auto set=[&](unsigned page,unsigned count,VGA_ApertureRoute route){
        assert(plan.count<3);plan.operations[plan.count++]={page,count,route};
    };
    auto ram=[&](unsigned page,unsigned count){set(page,count,VGA_ApertureRoute::Ram);};
	if (force_a000) {
		plan.base = 0xa0u;
		plan.mask = 0xffff & memory_mask;
		set( 0xa0u, 16, VGA_ApertureRoute::Selected );
		set( 0xb0u, 16, VGA_ApertureRoute::Empty ); // NTS: Windows 3.1 may have debug output functions that write to a second MDA display
	}
	else {
		switch ((miscellaneous >> 2) & 3) {
			case 0:
				plan.base = 0xa0u;
				switch (card) {
					case 1:
					case 2:
						plan.mask = 0x1ffff & memory_mask;
						break;
						/* NTS: Looking at the official ET4000 programming guide, it does in fact support the full 128KB */
					case 3:
					default:
						plan.mask = 0xffff & memory_mask;
						break;
				}
				if (extended_mode/*VESA BIOS or extended mode*/ && (window_size < 0x10000/*64KB*/ || window_literal)) {
					unsigned int pages = (window_size + 0xFFFu) >> 12u; /* bytes to pages, round up */
					if (pages > 32) pages = 32;
					assert(pages != 0u);

					/* map only what the window size determines, make the rest empty */
					set(0xa0u, pages, VGA_ApertureRoute::Selected );
					set(0xa0u + pages, 32 - pages, VGA_ApertureRoute::Empty );
				}
				else {
					/*full 128KB */
					set(0xa0u, 32, VGA_ApertureRoute::Selected );
				}
				break;
			case 1:
				plan.base = 0xa0u;
				plan.mask = 0xffff & memory_mask;
				set( 0xa0u, 16, VGA_ApertureRoute::Selected );
				if (fill_ram)
					ram( 0xb0u, 16);
				else
					set( 0xb0u, 16, VGA_ApertureRoute::Empty );
				break;
			case 2:
				plan.base = 0xb0u;
				plan.mask = 0x7fff & memory_mask;
				set( 0xb0u, 8, VGA_ApertureRoute::Selected );
				if (fill_ram) {
					ram( 0xa0u, 16 );
					ram( 0xb8u, 8 );
				} else {
					set( 0xa0u, 16, VGA_ApertureRoute::Empty );
					set( 0xb8u, 8, VGA_ApertureRoute::Empty );
				}
				break;
			case 3:
				plan.base = 0xb8u;
				plan.mask = 0x7fff & memory_mask;
				set( 0xb8u, 8, VGA_ApertureRoute::Selected );
				if (fill_ram) {
					ram( 0xa0u, 16 );
					ram( 0xb0u, 8 );
				} else {
					set( 0xa0u, 16, VGA_ApertureRoute::Empty );
					set( 0xb0u, 8, VGA_ApertureRoute::Empty );
				}
				break;
		}
	}
    return plan;
}
// Publication is deliberately separate from planning. Callers supply native
// non-allocating page-table stores; preserve even zero-count operations and
// source order. No validation/rollback or TLB flush is implied by this helper.
template<class Set,class Ram>
void VGA_PublishAperture(const VGA_AperturePlan &plan,Set set,Ram ram) {
    for(unsigned i=0;i<plan.count;++i){
        const auto &op=plan.operations[i];
        if(op.route==VGA_ApertureRoute::Ram)ram(op.page,op.count);
        else set(op.page,op.count,op.route);
    }
}
#endif
