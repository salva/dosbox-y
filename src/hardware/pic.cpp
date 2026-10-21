#include <vector>
#include <utility>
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

#include <assert.h>

#include "dosbox.h"
#include "inout.h"
#include "cpu.h"
#include "callback.h"
#include "logging.h"
#include "pic.h"
#include "timer.h"
#include <cmath>
#include <limits>
#include <vector>
#include <type_traits>
#include "setup.h"
#include "control.h"

extern bool enable_fpu;

#if defined(_MSC_VER)
# pragma warning(disable:4244) /* const fmath::local::uint64_t to double possible loss of data */
#endif

#define PIC_QUEUESIZE 8192

unsigned long PIC_irq_delay_ns = 0;

bool never_mark_cascade_in_service = false;
bool ignore_cascade_in_service = false;

struct PIC_Controller {
    Bitu icw_words;
    Bitu icw_index;
    bool special;
    bool auto_eoi;
    bool rotate_on_auto_eoi;
    bool single;
    bool request_issr;
    uint8_t vector_base;

    uint8_t input;      // input signal (directly set by raise/lower irq) used to filter for edge detect
    uint8_t edge;       // which signals are to be filtered for edge trigger
    uint8_t irr;        // request register
    uint8_t imr;        // mask register
    uint8_t imrr;       // mask register reversed (makes bit tests simpler)
    uint8_t isr;        // in service register
    uint8_t isrr;       // in service register reversed (makes bit tests simpler)
    uint8_t isr_ignore; // in service bits to ignore
    uint8_t active_irq; //currently active irq


    void set_imr(uint8_t val);

    void check_after_EOI(){
        //Update the active_irq as an EOI is likely to change that.
        update_active_irq();
        if((irr&imrr)&isrr) check_for_irq();
    }

    void update_active_irq() {
        if (auto_eoi) {
            assert(isr == 0);
        }

        if(isr == 0) {active_irq = 8; return;}
        for(uint8_t i = 0, s = 1; i < 8;i++, s<<=1){
            if (isr & s) {
                active_irq = i;
                return;
            }
        }
    }

    void check_for_irq();

    //Signals master/cpu that there is an irq ready.
    void activate();

    //Removes signal to master/cpu that there is an irq ready.
    void deactivate();

    void raise_irq(uint8_t val);

    void lower_irq(uint8_t val){
        uint8_t bit = 1 << ( val);
        input&=~bit;
        if(irr & bit) { //value will change (as it is currently active)
            irr&=~bit;
            if((bit&imrr)&isrr) { //not masked and not in service
                //This irq might have toggled PIC_IRQCheck/caused irq 2 on master, when it was raised.
                //If it is active, then recheck it, we can't just deactivate as there might be more IRQS raised.
                if(special || val < active_irq) check_for_irq();
            }
        }
    }

    //handles all bits and logic related to starting this IRQ, it does NOT start the interrupt on the CPU.
    void start_irq(uint8_t val);
};

int master_cascade_irq = -1;
static PIC_Controller pics[2];
static PIC_Controller& master = pics[0];
static PIC_Controller& slave  = pics[1];
Bitu PIC_Ticks = 0;
Bitu PIC_IRQCheck = 0; //Maybe make it a bool and/or ensure 32bit size (x86 dynamic core seems to assume 32 bit variable size)
Bitu PIC_IRQCheckPending = 0; //Maybe make it a bool and/or ensure 32bit size (x86 dynamic core seems to assume 32 bit variable size)
bool enable_slave_pic = true; /* if set, emulate slave with cascade to master. if clear, emulate only master, and no cascade (IRQ 2 is open) */
bool enable_pc_xt_nmi_mask = false;

void PIC_Controller::check_for_irq(){
    const uint8_t possible_irq = (irr&imrr)&isrr;
    if (possible_irq) {
        uint8_t a_irq = special?8:active_irq;

        if (ignore_cascade_in_service && this == &master && a_irq == (unsigned char)master_cascade_irq)
            a_irq++;

        for(uint8_t i = 0, s = 1; i < a_irq;i++, s<<=1){
            if ( possible_irq & s ) {
                //There is an irq ready to be served => signal master and/or cpu
                activate();
                return;
            }
        }
    }
    deactivate(); //No irq, remove signal to master and/or cpu
}

void PIC_Controller::raise_irq(uint8_t val){
    uint8_t bit = 1 << (val);

    // edge detect: only if the signal goes from low to high
    if (bit&edge&input) return;

    input|=bit;
    if((irr & bit)==0) { //value changed (as it is currently not active)
        irr|=bit;
        if((bit&imrr)&isrr) { //not masked and not in service
            if(special || val < active_irq) activate();
            else if (ignore_cascade_in_service && this == &master && val == (unsigned char)master_cascade_irq) activate();
        }
    }
}

void PIC_IRQCheckDelayed(Bitu val) {
    (void)val;//UNUSED
    PIC_IRQCheck = 1;
    PIC_IRQCheckPending = 0;
}

void PIC_Controller::set_imr(uint8_t val) {
    uint8_t change = (imr) ^ (val); //Bits that have changed become 1.
    imr  =  val;
    imrr = ~val;

    //Test if changed bits are set in irr and are not being served at the moment
    //Those bits have impact on whether the cpu emulation should be paused or not.
    if((irr & change)&isrr) check_for_irq();
}

void PIC_Controller::activate() { 
    //Stops CPU if master, signals master if slave
    if(this == &master) {
        //cycles 0, take care of the port IO stuff added in raise_irq base caller.
        if (!PIC_IRQCheckPending) {
            /* NTS: PIC_AddEvent by design caps CPU_Cycles to make the event happen on time */
            PIC_IRQCheckPending = 1;
            PIC_AddEvent(PIC_IRQCheckDelayed,(double)PIC_irq_delay_ns / 1000000,0);
        }
    } else {
        master.raise_irq(master_cascade_irq);
    }
}

void PIC_Controller::deactivate() { 
    //removes irq check value if master, signals master if slave
    if(this == &master) {
        /* NTS: DOSBox code used to set PIC_IRQCheck = 0 here.
         *
         *      That's actually not the way to handle it. Here's why:
         *
         *      What would happen if one device raised an IRQ (setting PIC_IRQCheck=1)
         *      then before dispatching IRQs, another device lowered an IRQ (setting PIC_IRQCheck=0).
         *
         *      Lowering the IRQ would reset the flag, and PIC_runIRQs() would never process
         *      any pending IRQs even though some are waiting.
         *
         *      It's better if we set the flag when raising an IRQ, and leave the flag set until
         *      PIC_runIRQs() determines there are no more IRQs to dispatch. Then and only then
         *      will PIC_runIRQs() clear the flag. */
    } else {
        /* just because ONE IRQ on the slave finished doesn't mean there aren't any others needing service! */
        if ((irr&imrr) == 0)
            master.lower_irq(master_cascade_irq);
        else
            LOG_MSG("Slave PIC: still to handle irr=%02x imrr=%02x isrr=%02x",irr,imrr,isrr);
    }
}

void PIC_Controller::start_irq(uint8_t val){
    irr&=~(1<<(val));
    if (!auto_eoi) {
        if (never_mark_cascade_in_service && this == &master && val == master_cascade_irq) {
            /* do nothing */
        }
        else {
            active_irq = val;
            isr |= 1<<(val);
            isrr = (~isr) | isr_ignore;
        }
    } else if (GCC_UNLIKELY(rotate_on_auto_eoi)) {
        LOG_MSG("rotate on auto EOI not handled");
    }
}

struct PICEntry {
    pic_tickindex_t index;
    Bitu value;
    PIC_EventHandler pic_event;
    PICEntry * next;
};

static struct {
    PICEntry entries[PIC_QUEUESIZE];
    PICEntry * free_entry;
    PICEntry * next_entry;
} pic_queue;

static void write_command(Bitu port,Bitu val,Bitu iolen) {
    (void)iolen;//UNUSED
    PIC_Controller * pic=&pics[(port==0x20/*IBM*/ || port==0x00/*PC-98*/) ? 0 : 1];

    if (GCC_UNLIKELY(val&0x10)) {       // ICW1 issued
        if (val&0x04) LOG_MSG("PIC: 4 byte interval not handled");
        if (val&0x08) LOG_MSG("PIC: level triggered mode not handled");
        if (val&0xe0) LOG_MSG("PIC: 8080/8085 mode not handled");
        pic->set_imr(0);
        pic->single=(val&0x02)==0x02;
        pic->icw_index=1;           // next is ICW2
        pic->icw_words=2 + (val&0x01);  // =3 if ICW4 needed
    } else if (GCC_UNLIKELY(val&0x08)) {    // OCW3 issued
        if (val&0x04) LOG_MSG("PIC: poll command not handled");
        if (val&0x02) {     // function select
            if (val&0x01) pic->request_issr=true;   /* select read interrupt in-service register */
            else pic->request_issr=false;           /* select read interrupt request register */
        }
        if (val&0x40) {     // special mask select
            if (val&0x20) pic->special = true;
            else pic->special = false;
            //Check if there are irqs ready to run, as the priority system has possibly been changed.
            pic->check_for_irq();
            LOG(LOG_PIC,LOG_NORMAL)("port %X : special mask %s",(int)port,(pic->special)?"ON":"OFF");
        }
    } else {    // OCW2 issued
        if (val&0x20) {     // EOI commands
            if (GCC_UNLIKELY(val&0x80)) LOG_MSG("rotate mode not supported");
            if (val&0x40) {     // specific EOI
                pic->isr &= ~(1<< (val-0x60));
                pic->isrr = (~pic->isr) | pic->isr_ignore;
                pic->check_after_EOI();
//              if (val&0x80);  // perform rotation
            } else {        // nonspecific EOI
                if (pic->active_irq != 8) { 
                    //If there is no irq in service, ignore the call, some games send an eoi to both pics when a sound irq happens (regardless of the irq).
                    pic->isr &= ~(1 << (pic->active_irq));
                    pic->isrr = (~pic->isr) | pic->isr_ignore;
                    pic->check_after_EOI();
                }
//              if (val&0x80);  // perform rotation
            }
        } else {
            if ((val&0x40)==0) {        // rotate in auto EOI mode
                if (val&0x80) pic->rotate_on_auto_eoi=true;
                else pic->rotate_on_auto_eoi=false;
            } else if (val&0x80) {
                LOG(LOG_PIC,LOG_NORMAL)("set priority command not handled");
            }   // else NOP command
        }
    }   // end OCW2
}

static void write_data(Bitu port,Bitu val,Bitu iolen) {
    (void)iolen;//UNUSED
    PIC_Controller * pic=&pics[(port==0x21/*IBM*/ || port==0x02/*PC-98*/) ? 0 : 1];

    switch(pic->icw_index) {
    case 0:                        /* mask register */
        pic->set_imr(val);
        break;
    case 1:                        /* icw2          */
        LOG(LOG_PIC,LOG_NORMAL)("%d:Base vector %X",port==0x21 ? 0 : 1,(int)val);
        pic->vector_base = val&0xf8;
        if(pic->icw_index++ >= pic->icw_words) pic->icw_index=0;
        else if(pic->single) pic->icw_index=3;      /* skip ICW3 in single mode */
        break;
    case 2:                         /* icw 3 */
        LOG(LOG_PIC,LOG_NORMAL)("%d:ICW 3 %X",port==0x21 ? 0 : 1,(int)val);
        if(pic->icw_index++ >= pic->icw_words) pic->icw_index=0;
        break;
    case 3:                         /* icw 4 */
        /*
            0       1 8086/8080  0 mcs-8085 mode
            1       1 Auto EOI   0 Normal EOI
            2-3    0x Non buffer Mode 
                   10 Buffer Mode Slave 
                   11 Buffer mode Master    
            4       Special/Not Special nested mode 
        */
        pic->auto_eoi=(val & 0x2)>0;
        
        LOG(LOG_PIC,LOG_NORMAL)("%d:ICW 4 %X",port==0x21 ? 0 : 1,(int)val);

        if ((val&0x01)==0) LOG_MSG("PIC:ICW4: %x, 8085 mode not handled",(int)val);
        if ((val&0x10)!=0) LOG_MSG("PIC:ICW4: %x, special fully-nested mode not handled",(int)val);

        if(pic->icw_index++ >= pic->icw_words) pic->icw_index=0;
        break;
    default:
        LOG(LOG_PIC,LOG_NORMAL)("ICW HUH? %X",(int)val);
        break;
    }
}


static Bitu read_command(Bitu port,Bitu iolen) {
    (void)iolen;//UNUSED
    PIC_Controller * pic=&pics[(port==0x20/*IBM*/ || port==0x00/*PC-98*/) ? 0 : 1];
    if (pic->request_issr){
        return pic->isr;
    } else {
        /* HACK: I found a PC-98 game "Steel Gun Nyan" that relies on setting the timer to Mode 3 (Square Wave)
         *       then polling the output through the master PIC's IRR to do delays. */
        if (pic == &master) {
            void TIMER_IRQ0Poll(void);
            TIMER_IRQ0Poll();
        }

        return pic->irr;
    }
}


static Bitu read_data(Bitu port,Bitu iolen) {
    (void)iolen;//UNUSED
    PIC_Controller * pic=&pics[(port==0x21/*IBM*/ || port==0x02/*PC-98*/) ? 0 : 1];
    return pic->imr;
}

/* PC/XT NMI mask register 0xA0. Documentation on the other bits
 * is sparse and spread across the internet, but many seem to
 * agree that bit 7 is used to enable/disable the NMI (1=enable,
 * 0=disable)
 *
 * Confirmed: IBM PCjr technical reference, BIOS source code.
 *            Some part of the code writes 0x80 to this port,
 *            then does some work, then writes 0x00.
 *
 * IBM PCjr definitions:
 *   bit[7]: Enable NMI
 *   bit[6]: IR test enable
 *   bit[5]: Select clock 1 input
 *   bit[4]: Disable HRQ */
static void pc_xt_nmi_write(Bitu port,Bitu val,Bitu iolen) {
    (void)iolen;//UNUSED
    (void)port;//UNUSED
    CPU_NMI_gate = (val & 0x80) ? true : false;
    CPU_Check_NMI();
}

void PIC_EdgeTrigger(Bitu irq,bool set) {
    if (IS_PC98_ARCH) {
        if (irq == 7) return;
    }
    else if (enable_slave_pic) { /* PC/AT emulation with slave PIC cascade to master */
        if (irq == 2) irq = 9;
    }
    else { /* PC/XT emulation with only master PIC */
        if (irq == 9) irq = 2;
        if (irq >= 8) return;
    }

    Bitu t = irq>7 ? (irq - 8): irq;
    PIC_Controller * pic=&pics[irq>7 ? 1 : 0];

    if (set) pic->edge |= 1u << (unsigned char)t;
    else pic->edge &= ~(1u << (unsigned char)t);
}

/* FIXME: This should be called something else that's true to the ISA bus, like PIC_PulseIRQ, not Activate IRQ.
 *        ISA interrupts are edge triggered, not level triggered. */
void PIC_ActivateIRQ(Bitu irq) {
    /* Remember what was once IRQ 2 on PC/XT is IRQ 9 on PC/AT */
    if (IS_PC98_ARCH) {
        if (irq == 7) {
            LOG(LOG_PIC,LOG_ERROR)("Attempted to raise IRQ %u, which is cascade IRQ",(int)irq);
            return; /* don't raise cascade IRQ */
        }
    }
    else if (enable_slave_pic) { /* PC/AT emulation with slave PIC cascade to master */
        if (irq == 2) irq = 9;
    }
    else { /* PC/XT emulation with only master PIC */
        if (irq == 9) irq = 2;
        if (irq >= 8) {
            LOG(LOG_PIC,LOG_ERROR)("Attempted to raise IRQ %u when slave PIC does not exist",(int)irq);
            return;
        }
    }

    Bitu t = irq>7 ? (irq - 8): irq;
    PIC_Controller * pic=&pics[irq>7 ? 1 : 0];

    pic->raise_irq(t);
}

void PIC_DeActivateIRQ(Bitu irq) {
    /* Remember what was once IRQ 2 on PC/XT is IRQ 9 on PC/AT */
    if (IS_PC98_ARCH) {
        if (irq == 7) return;
    }
    else if (enable_slave_pic) { /* PC/AT emulation with slave PIC cascade to master */
        if (irq == 2) irq = 9;
    }
    else { /* PC/XT emulation with only master PIC */
        if (irq == 9) irq = 2;
        if (irq >= 8) {
            LOG(LOG_PIC,LOG_ERROR)("Attempted to lower IRQ %u when slave PIC does not exist",(int)irq);
            return;
        }
    }

    Bitu t = irq>7 ? (irq - 8): irq;
    PIC_Controller * pic=&pics[irq>7 ? 1 : 0];
    pic->lower_irq(t);
}

unsigned int PIC_IRQ_hax[16] = { PIC_irq_hack_none };

void PIC_Set_IRQ_hack(int IRQ,unsigned int hack) {
    if (IRQ < 0 || IRQ >= 16) return;
    PIC_IRQ_hax[IRQ] = hack;
}

unsigned int PIC_parse_IRQ_hack_string(const char *str) {
    unsigned int res = PIC_irq_hack_none;
    std::string what;

    while (*str != 0) {
        while (*str == ' ') str++;
        if (*str == 0) break;

        what.clear();
        while (*str != 0 && *str != ' ')
            what += *str++;

        while (*str == ' ') str++;

        LOG_MSG("IRQ HACK: '%s'",what.c_str());

        if (what == "none")
            res  = PIC_irq_hack_none;
        else if (what == "cs_equ_ds")
            res |= PIC_irq_hack_cs_equ_ds;
    }

    return res;
}

static bool IRQ_hack_check_cs_equ_ds(const int IRQ) {
    (void)IRQ;

    uint16_t s_cs = SegValue(cs);
    uint16_t s_ds = SegValue(ds);

    if (s_cs >= 0xA000)
        return true; // don't complain about the BIOS ISR

    if (s_cs != s_ds) {
#if 0
        LOG(LOG_PIC,LOG_DEBUG)("Not dispatching IRQ %d according to IRQ hack. CS != DS",IRQ);
#endif
        return false;
    }

    return true;
}

static void slave_startIRQ(){
    uint8_t pic1_irq = 8;
    bool skipped_irq = false;
    const uint8_t p = (slave.irr & slave.imrr)&slave.isrr;
    const uint8_t max = slave.special?8:slave.active_irq;
    for(uint8_t i = 0,s = 1;i < max;i++, s<<=1) {
        if (p&s) {
            if (PIC_IRQ_hax[i+8] & PIC_irq_hack_cs_equ_ds) {
                if (!IRQ_hack_check_cs_equ_ds(i+8)) {
                    skipped_irq = true;
                    continue; // skip IRQ
                }
            }

            pic1_irq = i;
            break;
        }
    }

    if (GCC_UNLIKELY(pic1_irq == 8)) {
        if (!skipped_irq) {
            /* we have an IRQ routing problem. this code is supposed to emulate the fact that
             * what was once IRQ 2 on PC/XT is routed to IRQ 9 on AT systems, because IRQ 8-15
             * cascade to IRQ 2 on such systems. but it's nothing to E_Exit() over. */
            LOG(LOG_PIC,LOG_ERROR)("ISA PIC problem: IRQ %d (cascade) is active on master PIC without active IRQ 8-15 on slave PIC.",master_cascade_irq);
            slave.lower_irq(master_cascade_irq); /* clear it */
        }

        return;
    }

    slave.start_irq(pic1_irq);
    master.start_irq(master_cascade_irq);
    CPU_HW_Interrupt((unsigned int)slave.vector_base + (unsigned int)pic1_irq);
}

static void inline master_startIRQ(Bitu i){
    master.start_irq(i);
    CPU_HW_Interrupt(master.vector_base + i);
}

void PIC_runIRQs(void) {
    if (!GETFLAG(IF)) return;
    if (GCC_UNLIKELY(!PIC_IRQCheck)) return;
    if (GCC_UNLIKELY(cpudecoder==CPU_Core_Normal_Trap_Run)) return; // FIXME: Why?
    if (GCC_UNLIKELY(CPU_NMI_active)) return;
    if (GCC_UNLIKELY(CPU_NMI_pending)) {
        CPU_NMI_Interrupt(); // converts pending to active
        return; /* NMI has higher priority than PIC */
    }

    const uint8_t p = (master.irr & master.imrr)&master.isrr;
    uint8_t max = master.special?8:master.active_irq;
    uint8_t i,s;

    if (ignore_cascade_in_service && max == (unsigned char)master_cascade_irq)
        max++;

    for (i = 0,s = 1;i < max;i++, s<<=1){
        if (p&s) {
            if (PIC_IRQ_hax[i] & PIC_irq_hack_cs_equ_ds)
                if (!IRQ_hack_check_cs_equ_ds(i))
                    continue; // skip IRQ

            if ((int)i == master_cascade_irq) { //second pic, or will not match if master_cascade_irq == -1
                slave_startIRQ();
            } else {
                master_startIRQ(i);
            }
            break;
        }
    }

    if (slave.auto_eoi)
        slave.check_for_irq();
    if (master.auto_eoi)
        master.check_for_irq();

    /* continue (delayed) processing if more interrupts to handle */
    PIC_IRQCheck = 0;
    if (i != max) {
        if (!PIC_IRQCheckPending) {
            PIC_IRQCheckPending = 1;
            PIC_AddEvent(PIC_IRQCheckDelayed,(double)PIC_irq_delay_ns / 1000000,0);
        }
    }
}

void PIC_SetIRQMask(Bitu irq, bool masked) {
    Bitu t = irq>7 ? (irq - 8): irq;
    PIC_Controller * pic=&pics[irq>7 ? 1 : 0];
    //clear bit
    uint8_t bit = 1 <<(t);
    uint8_t newmask = pic->imr;
    newmask &= ~bit;
    if (masked) newmask |= bit;
    pic->set_imr(newmask);
}

void DEBUG_PICSignal(int irq,bool raise) {
    if (irq >= 0 && irq <= 15) {
        if (raise)
            PIC_ActivateIRQ((unsigned int)irq);
        else
            PIC_DeActivateIRQ((unsigned int)irq);
    }
}

void DEBUG_PICAck(int irq) {
    if (irq >= 0 && irq <= 15) {
        PIC_Controller * pic=&pics[irq>7 ? 1 : 0];

        pic->isr &= ~(1u << ((unsigned int)irq & 7U));
        pic->isrr = (~pic->isr) | pic->isr_ignore;
        pic->check_after_EOI();
    }
}

void DEBUG_PICMask(int irq,bool mask) {
    if (irq >= 0 && irq <= 15)
        PIC_SetIRQMask((unsigned int)irq,mask);
}

static void AddEntry(PICEntry * entry) {
    PICEntry * find_entry=pic_queue.next_entry;
    if (GCC_UNLIKELY(!find_entry)) {
        entry->next = nullptr;
        pic_queue.next_entry=entry;
    } else if (find_entry->index>entry->index) {
        pic_queue.next_entry=entry;
        entry->next=find_entry;
    } else while (find_entry) {
        if (find_entry->next) {
            /* See if the next index comes later than this one */
            if (find_entry->next->index > entry->index) {
                entry->next=find_entry->next;
                find_entry->next=entry;
                break;
            } else {
                find_entry=find_entry->next;
            }
        } else {
            entry->next=find_entry->next;
            find_entry->next=entry;
            break;
        }
    }
    Bits cycles=PIC_MakeCycles(pic_queue.next_entry->index-PIC_TickIndex());
    if (cycles<CPU_Cycles) {
        CPU_CycleLeft+=CPU_Cycles;
        CPU_Cycles=0;
    }
}

static bool InEventService = false;
static pic_tickindex_t srv_lag = 0;

pic_tickindex_t PIC_GetCurrentEventTime(void) {
    if (InEventService)
        return (pic_tickindex_t)PIC_Ticks + srv_lag;
    else
        return PIC_FullIndex();
}

void PIC_AddEvent(PIC_EventHandler handler,pic_tickindex_t delay,Bitu val) {
    if (GCC_UNLIKELY(!pic_queue.free_entry)) {
        LOG(LOG_PIC,LOG_ERROR)("Event queue full");
        return;
    }
    PICEntry * entry=pic_queue.free_entry;
    if(InEventService) entry->index = delay + srv_lag;
    else entry->index = delay + PIC_TickIndex();

    entry->pic_event=handler;
    entry->value=val;
    pic_queue.free_entry=pic_queue.free_entry->next;
    AddEntry(entry);
}

void PIC_RemoveSpecificEvents(PIC_EventHandler handler, Bitu val) {
    PICEntry * entry=pic_queue.next_entry;
    PICEntry * prev_entry = nullptr;
    while (entry) {
        if (GCC_UNLIKELY((entry->pic_event == handler)) && (entry->value == val)) {
            if (prev_entry) {
                prev_entry->next=entry->next;
                entry->next=pic_queue.free_entry;
                pic_queue.free_entry=entry;
                entry=prev_entry->next;
                continue;
            } else {
                pic_queue.next_entry=entry->next;
                entry->next=pic_queue.free_entry;
                pic_queue.free_entry=entry;
                entry=pic_queue.next_entry;
                continue;
            }
        }
        prev_entry=entry;
        entry=entry->next;
    }   
}

void PIC_RemoveEvents(PIC_EventHandler handler) {
    PICEntry * entry=pic_queue.next_entry;
    PICEntry * prev_entry = nullptr;
    while (entry) {
        if (GCC_UNLIKELY(entry->pic_event==handler)) {
            if (prev_entry) {
                prev_entry->next=entry->next;
                entry->next=pic_queue.free_entry;
                pic_queue.free_entry=entry;
                entry=prev_entry->next;
                continue;
            } else {
                pic_queue.next_entry=entry->next;
                entry->next=pic_queue.free_entry;
                pic_queue.free_entry=entry;
                entry=pic_queue.next_entry;
                continue;
            }
        }
        prev_entry=entry;
        entry=entry->next;
    }   
}

extern ClockDomain clockdom_DOSBox_cycles;

//#define DEBUG_CPU_CYCLE_OVERRUN
//#define DEBUG_PIC_IRQCHECK_VS_IRR

bool PIC_RunQueue(void) {
#if C_DEBUG
    bool IsDebuggerActive(void);
    bool IsDebuggerRunwatch(void);
    if (IsDebuggerActive() && !IsDebuggerRunwatch())
        return false;
#endif
#ifdef DEBUG_CPU_CYCLE_OVERRUN
    /* I/O delay can cause negative CPU_Cycles and PIC event / audio rendering issues */
    cpu_cycles_count_t overrun = -std::min(CPU_Cycles,(cpu_cycles_count_t)0);

    if (overrun > (CPU_CycleMax/100))
        LOG_MSG("PIC_RunQueue: CPU cycles count overrun by %ld (%.3fms)\n",(signed long)overrun,(double)overrun / CPU_CycleMax);
#endif

    /* Check to see if a new millisecond needs to be started */
    CPU_CycleLeft += CPU_Cycles;
    CPU_Cycles = 0;

#ifdef DEBUG_PIC_IRQCHECK_VS_IRR
    // WARNING: If the problem is the cascade interrupt un-acknowledged, this will give a false positive
    if (!PIC_IRQCheck && !PIC_IRQCheckPending && ((master.irr&master.imrr) != 0 || (slave.irr&slave.imrr) != 0))
        LOG_MSG("PIC_IRQCheck not set and interrupts pending");
#endif

    if (CPU_CycleLeft > 0) {
        if (PIC_IRQCheck)
            PIC_runIRQs();

        /* Check the queue for an entry */
        Bits index_nd=PIC_TickIndexND();
        InEventService = true;
        while (pic_queue.next_entry && (pic_queue.next_entry->index*CPU_CycleMax<=index_nd)) {
            PICEntry * entry=pic_queue.next_entry;
            pic_queue.next_entry=entry->next;
            srv_lag = entry->index;

            if (entry->pic_event != NULL)
                (entry->pic_event)(entry->value); // call the event handler
            else
                LOG(LOG_MISC,LOG_WARN)("PIC: Event in queue with NULL handler"); // This can happen after save state / load state

            /* Put the entry in the free list */
            entry->next=pic_queue.free_entry;
            pic_queue.free_entry=entry;
        }
        InEventService = false;

        /* Check when to set the new cycle end */
        if (pic_queue.next_entry) {
            Bits cycles=(Bits)(pic_queue.next_entry->index*CPU_CycleMax-index_nd);
            if (GCC_UNLIKELY(!cycles)) cycles=1;
            if (cycles<CPU_CycleLeft) {
                CPU_Cycles=cycles;
            } else {
                CPU_Cycles=CPU_CycleLeft;
            }
        } else CPU_Cycles=CPU_CycleLeft;
        CPU_CycleLeft-=CPU_Cycles;

        if (PIC_IRQCheck)
            PIC_runIRQs();
    }

    /* if we're out of cycles, then return false. don't execute any more instructions */
    if ((CPU_CycleLeft+CPU_Cycles) <= 0)
        return false;

    return true;
}

/* The TIMER Part */
struct TickerBlock {
    /* TODO: carry const char * field for name! */
    TIMER_TickHandler handler;
    TickerBlock * next;
};

static TickerBlock * firstticker = nullptr;

void TIMER_ShutdownTickHandlers() {
    unsigned int leftovers = 0;

    /* pull in the singly linked list from the front, hand over hand */
    while (firstticker != NULL) {
        TickerBlock *n = firstticker->next;
        delete firstticker;
        firstticker = n;
        leftovers++;
    }

    if (leftovers != 0)
        LOG(LOG_MISC,LOG_DEBUG)("TIMER: %u leftover handlers (clean up!).",leftovers);
}

void TIMER_DelTickHandler(TIMER_TickHandler handler) {
    TickerBlock * ticker=firstticker;
    TickerBlock * * tick_where=&firstticker;
    while (ticker) {
        if (ticker->handler==handler) {
            *tick_where=ticker->next;
            delete ticker;
            return;
        }
        tick_where=&ticker->next;
        ticker=ticker->next;
    }
}

void TIMER_AddTickHandler(TIMER_TickHandler handler) {
    TickerBlock * newticker=new TickerBlock;
    newticker->next=firstticker;
    newticker->handler=handler;
    firstticker=newticker;
}

extern Bitu time_limit_ms;

static unsigned long PIC_benchstart = 0;
static unsigned long PIC_tickstart = 0;

extern void GFX_SetTitle(int32_t cycles, int frameskip, Bits timing, bool paused);
void TIMER_AddTick(void) {
    /* Setup new amount of cycles for PIC */
    PIC_Ticks++;
    if ((PIC_Ticks&0x3fff) == 0) {
        unsigned long ticks = GetTicks();
        int delta = int((PIC_Ticks-PIC_tickstart)*10000/(ticks-PIC_benchstart)+5);
        GFX_SetTitle(-1,-1,delta,false);
        PIC_benchstart = ticks;
        PIC_tickstart = PIC_Ticks;
    }
    CPU_CycleLeft += CPU_CycleMax + CPU_Cycles;
    CPU_Cycles = 0;

    /* timeout */
    if (time_limit_ms != 0 && PIC_Ticks >= time_limit_ms)
        throw int(1);

    /* Go through the list of scheduled events and lower their index with 1000 */
    PICEntry * entry=pic_queue.next_entry;
    while (entry) {
        entry->index -= 1.0;
        entry=entry->next;
    }

    /* Call our list of ticker handlers */
    TickerBlock * ticker=firstticker;
    while (ticker) {
        TickerBlock * nextticker=ticker->next;
        ticker->handler();
        ticker=nextticker;
    }
}

static IO_WriteHandleObject PCXT_NMI_WriteHandler;

static IO_ReadHandleObject ReadHandler[4];
static IO_WriteHandleObject WriteHandler[4];

void PIC_Reset(Section *sec) {
    (void)sec;//UNUSED

    ReadHandler[0].Uninstall();
    ReadHandler[1].Uninstall();
    WriteHandler[0].Uninstall();
    WriteHandler[1].Uninstall();
    ReadHandler[2].Uninstall();
    ReadHandler[3].Uninstall();
    WriteHandler[2].Uninstall();
    WriteHandler[3].Uninstall();
    PCXT_NMI_WriteHandler.Uninstall();

    /* NTS: Parsing this on reset allows PIC configuration changes on reboot instead of restarting the entire emulator */
    Section_prop * section=static_cast<Section_prop *>(control->GetSection("dosbox"));
    assert(section != NULL);

    enable_slave_pic = section->Get_bool("enable slave pic");
    enable_pc_xt_nmi_mask = section->Get_bool("enable pc nmi mask");
    never_mark_cascade_in_service = section->Get_bool("cascade interrupt never in service");

    {
        std::string x = section->Get_string("cascade interrupt ignore in service");

        if (x == "1" || x == "true")
            ignore_cascade_in_service = true;
        else if (x == "0" || x == "false")
            ignore_cascade_in_service = false;
        else {
            // auto
            if (IS_PC98_ARCH)
                ignore_cascade_in_service = true;
            else
                ignore_cascade_in_service = false;
        }

        LOG(LOG_MISC,LOG_DEBUG)("PIC: Ignore cascade in service=%u",ignore_cascade_in_service);
    }

    if (enable_slave_pic && machine == MCH_PCJR && enable_pc_xt_nmi_mask) {
        LOG(LOG_MISC,LOG_DEBUG)("PIC_Reset(): PCjr emulation with NMI mask register requires disabling slave PIC (IRQ 8-15)");
        enable_slave_pic = false;
    }

    if (!enable_slave_pic && IS_PC98_ARCH)
        LOG(LOG_MISC,LOG_DEBUG)("PIC_Reset(): PC-98 emulation without slave PIC (IRQ 8-15) is unusual");

    /* NTS: This is a good guess. But the 8259 is static circuitry and not driven by a clock.
     *      But the ability to respond to interrupts is limited by the CPU, too. */
    PIC_irq_delay_ns = 1000000000UL / (unsigned long)PIT_TICK_RATE;
    {
        int x = section->Get_int("irq delay ns");
        if (x >= 0) PIC_irq_delay_ns = (unsigned int)x;
    }

    if (enable_slave_pic)
        master_cascade_irq = IS_PC98_ARCH ? 7 : 2;
    else
        master_cascade_irq = -1;

    // LOG
    LOG(LOG_MISC,LOG_DEBUG)("PIC_Reset(): reinitializing PIC controller (cascade=%d)",master_cascade_irq);

    /* Setup pic0 and pic1 with initial values like DOS has normally */
    PIC_Ticks=0;
    PIC_IRQCheck=0;
    for (Bitu i=0;i<2;i++) {
        pics[i].auto_eoi=false;
        pics[i].rotate_on_auto_eoi=false;
        pics[i].request_issr=false;
        pics[i].special=false;
        pics[i].single=false;
        pics[i].icw_index=0;
        pics[i].icw_words=0;
        pics[i].irr = pics[i].isr = pics[i].imrr = 0;
        pics[i].isrr = pics[i].imr = 0xff;
        pics[i].isr_ignore = 0x00;
        pics[i].edge = 0x00;
        pics[i].input = 0x00;
        pics[i].active_irq = 8;
    }

    /* PC-98: By default (but an option otherwise)
     *        initialize the PIC so that reading the command port
     *        produces the ISR status not the IRR status.
     *
     *        The reason the option is on by default, is that there
     *        is PC-98 programming literature that recommends reading
     *        ISR status before acknowledging interrupts (to avoid
     *        conflicts with other ISR handlers perhaps). So it's
     *        probably a common convention.
     *
     * Notes: "Blackbird" by Vivian needs this in order for the FM interrupt
     *        to continue working. A bug in the FM interrupt routine programs
     *        only the master PIC into this mode but then reads from the slave
     *        which is not necessarily initialized into this mode and may return
     *        the IRR register instead, causing the game to misinterpret
     *        incoming interrupts as in-service. */
    if (IS_PC98_ARCH) {
		Section_prop * pc98_section = static_cast<Section_prop *>(control->GetSection("pc98"));
		if (pc98_section != NULL && pc98_section->Get_bool("pc-98 pic init to read isr"))
			pics[0].request_issr = pics[1].request_issr = true;
	}

    /* IBM: IRQ 0-15 is INT 0x08-0x0F, 0x70-0x7F
     * PC-98: IRQ 0-15 is INT 0x08-0x17 */
    master.vector_base = 0x08;
    slave.vector_base = IS_PC98_ARCH ? 0x10 : 0x70;

    for (Bitu i=0;i < 16;i++)
        PIC_SetIRQMask(i,true);

    PIC_SetIRQMask(0,false);                    /* Enable system timer */
    PIC_SetIRQMask(1,false);                    /* Enable keyboard interrupt */
    PIC_SetIRQMask(8,false);                    /* Enable RTC IRQ */

    if (master_cascade_irq >= 0) {
        PIC_SetIRQMask((unsigned int)master_cascade_irq,false);/* Enable second pic */

        if (ignore_cascade_in_service)
            pics[0].isr_ignore |= 1u << (unsigned char)master_cascade_irq;
    }

    // IBM AT POST enables the 80287 error interrupt after detecting the FPU.
    if (enable_slave_pic && !IS_PC98_ARCH && enable_fpu)
        PIC_SetIRQMask(13, false);

    /* I/O port map
     *
     * IBM PC/XT/AT     NEC PC-98        A0
     * ---------------------------------------
     * 0x20             0x00             0
     * 0x21             0x02             1
     * 0xA0             0x08             0
     * 0xA1             0x0A             1
     */

    ReadHandler[0].Install(IS_PC98_ARCH ? 0x00 : 0x20,read_command,IO_MB);
    ReadHandler[1].Install(IS_PC98_ARCH ? 0x02 : 0x21,read_data,IO_MB);
    WriteHandler[0].Install(IS_PC98_ARCH ? 0x00 : 0x20,write_command,IO_MB);
    WriteHandler[1].Install(IS_PC98_ARCH ? 0x02 : 0x21,write_data,IO_MB);

    /* the secondary slave PIC takes priority over PC/XT NMI mask emulation */
    if (enable_slave_pic) {
        ReadHandler[2].Install(IS_PC98_ARCH ? 0x08 : 0xa0,read_command,IO_MB);
        ReadHandler[3].Install(IS_PC98_ARCH ? 0x0A : 0xa1,read_data,IO_MB);
        WriteHandler[2].Install(IS_PC98_ARCH ? 0x08 : 0xa0,write_command,IO_MB);
        WriteHandler[3].Install(IS_PC98_ARCH ? 0x0A : 0xa1,write_data,IO_MB);
    }
    else if (!IS_PC98_ARCH && enable_pc_xt_nmi_mask) {
        PCXT_NMI_WriteHandler.Install(0xa0,pc_xt_nmi_write,IO_MB);
    }
}

void PIC_Destroy(Section* sec) {
    (void)sec;//UNUSED
}

void Init_PIC() {
    Bitu i;

    LOG(LOG_MISC,LOG_DEBUG)("Init_PIC()");

    /* Initialize the pic queue */
    for (i=0;i<PIC_QUEUESIZE-1;i++) {
        pic_queue.entries[i].next=&pic_queue.entries[i+1];

        // savestate compatibility
        pic_queue.entries[i].pic_event = nullptr;
    }
    pic_queue.entries[PIC_QUEUESIZE-1].next = nullptr;
    pic_queue.free_entry=&pic_queue.entries[0];
    pic_queue.next_entry = nullptr;

    AddExitFunction(AddExitFunctionFuncPair(PIC_Destroy));
    AddVMEventFunction(VM_EVENT_RESET,AddVMEventFunctionFuncPair(PIC_Reset));
}

#if C_DEBUG
void DEBUG_LogPIC_C(PIC_Controller &pic) {
    LOG_MSG("%s interrupt controller state",&pic == &master ? "Master" : "Slave");
    LOG_MSG("ICW %u/%u special=%u auto-eoi=%u rotate-eoi=%u single=%u request_issr=%u vectorbase=0x%02x active_irq=%u isr=%02x isrr=%02x isrignore=%02x",
        (unsigned int)pic.icw_index,
        (unsigned int)pic.icw_words,
        pic.special?1:0,
        pic.auto_eoi?1:0,
        pic.rotate_on_auto_eoi?1:0,
        pic.single?1:0,
        pic.request_issr?1:0,
        pic.vector_base,
        pic.active_irq,
        pic.isr,
        pic.isrr,
        pic.isr_ignore);

    LOG_MSG("IRQ INT#  Req /Mask/Serv");
    for (unsigned int si=0;si < 8;si++) {
        unsigned int IRQ = si + (&pic == &slave ? 8 : 0);
        unsigned int CPUINT = pic.vector_base + si;

        LOG_MSG("%3u 0x%02X   %c    %c    %c   %s",
            IRQ,
            CPUINT,
            (pic.irr & (1U << si))?'R':' ',
            (pic.imr & (1U << si))?'M':' ',
            (pic.isr & (1U << si))?'S':' ',
            ((unsigned int)IRQ == (unsigned int)master_cascade_irq) ? "CASCADE" : "");
    }
}

void DEBUG_LogPIC(void) {
    DEBUG_LogPIC_C(master);
    if (enable_slave_pic) DEBUG_LogPIC_C(slave);
}
#endif

// PIC_EventHandlers
extern void *cmos_timerevent_PIC_Event;						// Cmos.cpp
extern void *DISNEY_disable_PIC_Event;						// Disney.cpp
extern void *GUS_TimerEvent_PIC_Event;						// Gus.cpp
#if C_IPX
//extern void *IPX_AES_EventHandler_PIC_Event;			// Ipx.cpp
#endif
extern void *KEYBOARD_TransferBuffer_PIC_Event;		// Keyboard.cpp
extern void *MOUSE_Limit_Events_PIC_Event;				// Mouse.cpp
extern void *MPU401_Event_PIC_Event;							// Mpu401.cpp
extern void *DMA_Silent_Event_PIC_Event;					// Sblaster.cpp
extern void *DMA_DAC_Event_PIC_Event;
extern void *DSP_FinishReset_PIC_Event;
extern void *DSP_RaiseIRQEvent_PIC_Event;
extern void *END_DMA_Event_PIC_Event;
extern void *Parallel_EventHandler_PIC_Event;
#if C_PRINTER
extern void *PRINTER_EventHandler_PIC_Event;
extern bool PRINTER_CheckpointEventValue(Bitu);
#endif
extern bool PARALLEL_CheckpointEventValue(Bitu);
extern void *Serial_EventHandler_PIC_Event;				// Serialport.cpp
extern void *PIT0_Event_PIC_Event;								// Timer.cpp
extern void *VGA_DisplayStartLatch_PIC_Event;			// Vga.cpp
extern void *VGA_DrawEGASingleLine_PIC_Event;
//extern void *VGA_DrawPart_PIC_Event;
extern void *VGA_DrawSingleLine_PIC_Event;
extern void *VGA_Other_VertInterrupt_PIC_Event;
extern void *VGA_PanningLatch_PIC_Event;
extern void *VGA_SetupDrawing_PIC_Event;
extern void *VGA_VertInterrupt_PIC_Event;
extern void *VGA_VerticalTimer_PIC_Event;
extern void *PIC_IRQCheckDelayed_PIC_Event;

//extern void *NE2000_TX_Event_PIC_Event;						// Ne2000.cpp


// PIC_TimerHandlers
#if C_IPX
//extern void *IPX_ClientLoop_PIC_Timer;						// Ipx.cpp
//extern void *IPX_ServerLoop_PIC_Timer;						// Ipxserver.cpp
#endif
extern void *KEYBOARD_TickHandler_PIC_Timer;			// Keyboard.cpp
extern void *KEYBOARD_TickHandler_PIC_Timer;			// Keyboard.cpp
//extern void *MIXER_Mix_NoSound_PIC_Timer;					// Mixer.cpp
extern void *MIXER_Mix_PIC_Timer;

//extern void *NE2000_Poller_PIC_Event;							// Ne2000.cpp

extern void *fmport_a_pic_event_PIC_Event;
extern void *fmport_b_pic_event_PIC_Event;
extern void *PC98_Mouse_Tick_PIC_Event;						// Keyboard.cpp
void PC98_Mouse_RestoreTick(void);

const void *pic_state_event_table[] = {
	NULL,
	cmos_timerevent_PIC_Event,
	DISNEY_disable_PIC_Event,
	GUS_TimerEvent_PIC_Event,
#if C_IPX	
//	IPX_AES_EventHandler_PIC_Event,
#endif	
	KEYBOARD_TransferBuffer_PIC_Event,
	MOUSE_Limit_Events_PIC_Event,
	MPU401_Event_PIC_Event,
	DMA_Silent_Event_PIC_Event,
	DSP_FinishReset_PIC_Event,
	DSP_RaiseIRQEvent_PIC_Event,
	DMA_DAC_Event_PIC_Event,
	END_DMA_Event_PIC_Event,
	END_DMA_Event_PIC_Event,
	Serial_EventHandler_PIC_Event,
	PIT0_Event_PIC_Event,
	VGA_DisplayStartLatch_PIC_Event,
	VGA_DrawEGASingleLine_PIC_Event,
	//VGA_DrawPart_PIC_Event,
	VGA_DrawSingleLine_PIC_Event,
	VGA_Other_VertInterrupt_PIC_Event,
	VGA_PanningLatch_PIC_Event,
	VGA_SetupDrawing_PIC_Event,
	VGA_VertInterrupt_PIC_Event,
	VGA_VerticalTimer_PIC_Event,
	fmport_a_pic_event_PIC_Event,
	fmport_b_pic_event_PIC_Event,
	PIC_IRQCheckDelayed_PIC_Event,

	//NE2000_TX_Event_PIC_Event,
	PC98_Mouse_Tick_PIC_Event,	// last, so the indexes of the others stay as older states have them
};


const void *pic_state_timer_table[] = {
	NULL,
#if C_IPX	
//	IPX_ClientLoop_PIC_Timer,
//	IPX_ServerLoop_PIC_Timer,
#endif	
	KEYBOARD_TickHandler_PIC_Timer,
	KEYBOARD_TickHandler_PIC_Timer,
	//MIXER_Mix_NoSound_PIC_Timer,
	MIXER_Mix_PIC_Timer,

	//NE2000_Poller_PIC_Event,
};



// Strict logical queue preflight, observational and allocation-free. Validate
// membership before dereference: corrupted links must not become host reads.
static bool PIC_LogicalCallbackKnown(PIC_EventHandler handler);
const char *PIC_CheckpointQueueRejection() {
    if(InEventService)return "pic_event_service_active";
    bool seen[PIC_QUEUESIZE]={};unsigned visited=0;
    auto slot=[](const PICEntry *entry)->int {
        const uintptr_t address=reinterpret_cast<uintptr_t>(entry);
        const uintptr_t base=reinterpret_cast<uintptr_t>(&pic_queue.entries[0]);
        if(address<base || address-base>=sizeof(pic_queue.entries) ||
           (address-base)%sizeof(PICEntry))return -1;
        return int((address-base)/sizeof(PICEntry));
    };
    pic_tickindex_t previous=0;bool first=true;
    for(const PICEntry *entry=pic_queue.next_entry;entry;entry=entry->next) {
        const int index=slot(entry);
        if(index<0 || seen[index])return "pic_queue_links_invalid";
        seen[index]=true;++visited;
        if(!std::isfinite(entry->index))return "pic_queue_clock_invalid";
        if(!first && entry->index<previous)return "pic_queue_order_invalid";
        first=false;previous=entry->index;
        if(!PIC_LogicalCallbackKnown(entry->pic_event))return "pic_queue_callback_unqualified";
    }
    for(const PICEntry *entry=pic_queue.free_entry;entry;entry=entry->next) {
        const int index=slot(entry);
        if(index<0 || seen[index])return "pic_queue_links_invalid";
        seen[index]=true;++visited;
    }
    return visited==PIC_QUEUESIZE ? "" : "pic_queue_partition_invalid";
}
// PIC strict queue preflight end

bool PIC_CheckpointEventPending(PIC_EventHandler handler,bool &pending) {
    pending=false;
    if(!handler || *PIC_CheckpointQueueRejection())return false;
    for(const PICEntry *entry=pic_queue.next_entry;entry;entry=entry->next)
        if(entry->pic_event==handler){pending=true;break;}
    return true;
}

// Logical queue record only. Controller, tick epoch, service lag and tick-handler
// ownership must be coordinated by the outer PIC payload before qualification.
struct PIC_LogicalCallback {const char *name;const void *address;};
static const PIC_LogicalCallback pic_logical_callbacks[]={
    {"cmos_timerevent",cmos_timerevent_PIC_Event},
    {"DISNEY_disable",DISNEY_disable_PIC_Event},
    {"GUS_TimerEvent",GUS_TimerEvent_PIC_Event},
    {"KEYBOARD_TransferBuffer",KEYBOARD_TransferBuffer_PIC_Event},
    {"MOUSE_Limit_Events",MOUSE_Limit_Events_PIC_Event},
    {"MPU401_Event",MPU401_Event_PIC_Event},
    {"DMA_Silent_Event",DMA_Silent_Event_PIC_Event},
    {"DSP_FinishReset",DSP_FinishReset_PIC_Event},
    {"DSP_RaiseIRQEvent",DSP_RaiseIRQEvent_PIC_Event},
    {"DMA_DAC_Event",DMA_DAC_Event_PIC_Event},
    {"END_DMA_Event",END_DMA_Event_PIC_Event},
    {"Serial_EventHandler",Serial_EventHandler_PIC_Event},
    {"Parallel_EventHandler",Parallel_EventHandler_PIC_Event},
#if C_PRINTER
    {"PRINTER_EventHandler",PRINTER_EventHandler_PIC_Event},
#endif
    {"PIT0_Event",PIT0_Event_PIC_Event},
    {"VGA_DisplayStartLatch",VGA_DisplayStartLatch_PIC_Event},
    {"VGA_DrawEGASingleLine",VGA_DrawEGASingleLine_PIC_Event},
    {"VGA_DrawSingleLine",VGA_DrawSingleLine_PIC_Event},
    {"VGA_Other_VertInterrupt",VGA_Other_VertInterrupt_PIC_Event},
    {"VGA_PanningLatch",VGA_PanningLatch_PIC_Event},
    {"VGA_SetupDrawing",VGA_SetupDrawing_PIC_Event},
    {"VGA_VertInterrupt",VGA_VertInterrupt_PIC_Event},
    {"VGA_VerticalTimer",VGA_VerticalTimer_PIC_Event},
    {"fmport_a_pic_event",fmport_a_pic_event_PIC_Event},
    {"fmport_b_pic_event",fmport_b_pic_event_PIC_Event},
    {"PIC_IRQCheckDelayed",PIC_IRQCheckDelayed_PIC_Event},
};
// Strict logical admission and semantic encoding must share one registry. The
// legacy positional table intentionally lacks newer logical-only device owners.
static bool PIC_LogicalCallbackKnown(PIC_EventHandler handler) {
    if(!handler)return true;
    for(const auto &callback:pic_logical_callbacks)
        if(callback.address && reinterpret_cast<uintptr_t>(callback.address)==reinterpret_cast<uintptr_t>(handler))return true;
    return false;
}


#include "pic_logical_clock.h"

extern bool SERIAL_CheckpointEventValue(Bitu);

struct PIC_QueueStage {
    struct Record {pic_tickindex_t clock=0;Bitu value=0;PIC_EventHandler callback=nullptr;};
    std::vector<Record> records;
    void commit() const noexcept {
        const auto count=records.size();
        for(unsigned i=0;i<PIC_QUEUESIZE;++i){
            auto &entry=pic_queue.entries[i];entry=PICEntry{};
            if(i<count){entry.index=records[i].clock;entry.value=records[i].value;
                entry.pic_event=records[i].callback;
                entry.next=i+1<count?&pic_queue.entries[i+1]:nullptr;
            }else entry.next=i+1<PIC_QUEUESIZE?&pic_queue.entries[i+1]:nullptr;
        }
        pic_queue.next_entry=count?&pic_queue.entries[0]:nullptr;
        pic_queue.free_entry=count<PIC_QUEUESIZE?&pic_queue.entries[count]:nullptr;
    }
};
static bool PIC_LogicalQueueBytes(std::string &bytes,bool install,bool encode,
                                 PIC_QueueStage *prepared=nullptr) {
    if(InEventService)return false;
    // Queue order is logical, including equal-time ordering. Native pool slots
    // and free-list links are rebuilt, not state-file compatibility semantics.
    using Staged=PIC_QueueStage::Record;
    size_t at=4;bool ok=true;
    std::string output="PQ03";
    auto integer=[&](uint64_t &value,unsigned width) {
        if(encode){for(unsigned j=0;j<width;++j)output.push_back(char(value>>(8*j)));}
        else {if(at>bytes.size() || width>bytes.size()-at){ok=false;return;}value=0;
            for(unsigned j=0;j<width;++j)value|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);at+=width;}
    };
    uint64_t count=0;
    if(encode){
        if(*PIC_CheckpointQueueRejection())return false;
        for(auto entry=pic_queue.next_entry;entry;entry=entry->next)++count;
    }else if(bytes.size()<6 || bytes.compare(0,4,"PQ03"))return false;
    integer(count,2);
    if(!ok || count>PIC_QUEUESIZE)return false;
    std::vector<Staged> staged(static_cast<size_t>(count));
    const PICEntry *source=pic_queue.next_entry;
    for(unsigned i=0;i<count;++i) {
        auto &record=staged[i];
        if(encode){record.clock=source->index;record.value=source->value;record.callback=source->pic_event;source=source->next;}
        if(!PIC_LogicalClock(encode?output:bytes,at,record.clock,encode))return false;uint64_t value=encode?record.value:0;integer(value,8);
        if(value>std::numeric_limits<Bitu>::max())ok=false;record.value=Bitu(value);
        // Stable ASCII identity, not legacy table index or host function address.
        std::string name;
        if(encode) {
            for(const auto &binding:pic_logical_callbacks)
                if(binding.address && reinterpret_cast<uintptr_t>(binding.address)==reinterpret_cast<uintptr_t>(record.callback)){
                    if(!name.empty() && name!=binding.name)return false;name=binding.name;}
            if(record.callback && name.empty())return false;
        }
        uint64_t length=encode?name.size():0;integer(length,1);
        if(length>255)return false; // zero is the explicit null callback
        if(encode)output+=name;
        else {
            if(at+length>bytes.size())return false;name=bytes.substr(at,length);at+=length;
            for(const auto &binding:pic_logical_callbacks)if(name==binding.name && binding.address)
                record.callback=reinterpret_cast<PIC_EventHandler>(const_cast<void*>(binding.address));
            if(length && !record.callback)return false;
        }
    }
    for(const auto &record:staged)
        if(record.callback==reinterpret_cast<PIC_EventHandler>(Parallel_EventHandler_PIC_Event) &&
           !PARALLEL_CheckpointEventValue(record.value))return false;
    for(const auto &record:staged)
        if(record.callback==reinterpret_cast<PIC_EventHandler>(Serial_EventHandler_PIC_Event) &&
           !SERIAL_CheckpointEventValue(record.value))return false;
#if C_PRINTER
    for(const auto &record:staged)
        if(record.callback==reinterpret_cast<PIC_EventHandler>(PRINTER_EventHandler_PIC_Event) &&
           !PRINTER_CheckpointEventValue(record.value))return false;
#endif
    if(!ok || (!encode && at!=bytes.size()))return false;
    for(size_t i=1;i<staged.size();++i)
        if(staged[i].clock<staged[i-1].clock)return false;
    if(encode){bytes.swap(output);return true;}
    if(prepared)prepared->records=std::move(staged);
    else if(install){PIC_QueueStage stage;stage.records=std::move(staged);stage.commit();}
    return true;
}
// PIC logical queue record end

// Complete logical record staging. Tick handlers must match the destination's
// existing owned list exactly; never delete/recreate externally owned handlers.
struct PIC_LogicalStage final : SaveState::FileInstallStage {
    PIC_QueueStage queue;
    PIC_Controller controllers[2];
    Bitu ticks=0,irq=0,pending=0;pic_tickindex_t lag=0;
    bool used=false;
    std::vector<std::pair<const TickerBlock*,void*>> tickers;
    bool policies[4];uint64_t delay=0;unsigned hacks[16];
    bool commit() noexcept override {
        if(used)return false;used=true;
        if(machine!=MCH_VGA || InEventService ||
           policies[0]!=enable_slave_pic || policies[1]!=enable_pc_xt_nmi_mask ||
           policies[2]!=never_mark_cascade_in_service || policies[3]!=ignore_cascade_in_service ||
           delay!=PIC_irq_delay_ns)return false;
        for(unsigned i=0;i<16;++i)if(hacks[i]!=PIC_IRQ_hax[i])return false;
        const auto *ticker=firstticker;
        for(const auto &expected:tickers){
            if(ticker!=expected.first || reinterpret_cast<void*>(ticker->handler)!=expected.second)return false;
            ticker=ticker->next;
        }
        if(ticker)return false;
        queue.commit();pics[0]=controllers[0];pics[1]=controllers[1];
        PIC_Ticks=ticks;PIC_IRQCheck=irq;PIC_IRQCheckPending=pending;srv_lag=lag;
        return true;
    }
};
static bool PIC_LogicalBytes(std::string &bytes,bool install,bool encode,
                            PIC_LogicalStage *prepared=nullptr) {
    if(machine!=MCH_VGA || InEventService)return false;
    size_t at=0;bool ok=true;
    auto integer=[&](uint64_t &value,unsigned width) {
        if(encode)for(unsigned j=0;j<width;++j)bytes.push_back(char(value>>(8*j)));
        else {if(at+width>bytes.size()){ok=false;return;}value=0;
            for(unsigned j=0;j<width;++j)value|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);at+=width;}
    };
    auto field=[&](auto &value,unsigned width,uint64_t maximum) {
        uint64_t v=encode?uint64_t(value):0;integer(v,width);
        if(v>maximum)ok=false;
        if(!encode)value=static_cast<typename std::remove_reference<decltype(value)>::type>(v);
    };
    if(encode)bytes="PC03";
    else {if(bytes.size()<4||bytes.compare(0,4,"PC03"))return false;at=4;}
    Bitu ticks=PIC_Ticks,irq=PIC_IRQCheck,pending=PIC_IRQCheckPending;
    field(ticks,8,std::numeric_limits<Bitu>::max());field(irq,1,1);field(pending,1,1);
    pic_tickindex_t lag=srv_lag;
    if(!PIC_LogicalClock(bytes,at,lag,encode))return false;
    // Configuration is a precondition, not an import side effect.
    bool config[]={enable_slave_pic,enable_pc_xt_nmi_mask,never_mark_cascade_in_service,ignore_cascade_in_service};
    for(bool expected:config){bool actual=expected;field(actual,1,1);if(actual!=expected)ok=false;}
    uint64_t irq_delay=PIC_irq_delay_ns;integer(irq_delay,8);if(irq_delay!=PIC_irq_delay_ns)ok=false;
    // These flags alter dispatch eligibility using guest CS/DS. They are
    // configuration preconditions, not state to silently replace on import.
    for(unsigned expected:PIC_IRQ_hax){uint64_t actual=expected;integer(actual,4);if(actual!=expected)ok=false;}

    PIC_Controller controllers[2]={pics[0],pics[1]};
    for(auto &p:controllers){
        field(p.icw_words,1,4);field(p.icw_index,1,3);
        field(p.special,1,1);field(p.auto_eoi,1,1);field(p.rotate_on_auto_eoi,1,1);
        field(p.single,1,1);field(p.request_issr,1,1);
        field(p.vector_base,1,255);field(p.input,1,255);field(p.edge,1,255);
        field(p.irr,1,255);field(p.imr,1,255);field(p.imrr,1,255);
        field(p.isr,1,255);field(p.isrr,1,255);field(p.isr_ignore,1,255);field(p.active_irq,1,8);
        if(p.imrr!=uint8_t(~p.imr)||p.isrr!=uint8_t((~p.isr)|p.isr_ignore)|| (p.auto_eoi&&p.isr))ok=false;
        unsigned active=8;for(unsigned bit=0;bit<8;++bit)if(p.isr&(1u<<bit)){active=bit;break;}
        if(active!=p.active_irq)ok=false;
    }
    // Detect cycles before traversing; enforce the selected file schema bound.
    const TickerBlock *slow=firstticker,*fast=firstticker;
    while(fast&&fast->next){slow=slow->next;fast=fast->next->next;if(slow==fast)return false;}
    unsigned ticker_count=0;
    for(const TickerBlock *ticker=firstticker;ticker;ticker=ticker->next){
        if(++ticker_count>256)return false;
        const char *name=nullptr;
        const uintptr_t address=reinterpret_cast<uintptr_t>(ticker->handler);
        if(address==reinterpret_cast<uintptr_t>(KEYBOARD_TickHandler_PIC_Timer))name="KEYBOARD_TickHandler";
        else if(address==reinterpret_cast<uintptr_t>(MIXER_Mix_PIC_Timer))name="MIXER_Mix";
        if(!name||!ticker->handler)return false;
        uint64_t length=encode?strlen(name):0;integer(length,1);
        if(!length||length>255)return false;
        if(encode)bytes+=name;
        else {if(at+length>bytes.size()||bytes.compare(at,length,name))return false;at+=length;}
    }
    uint64_t terminator=0;integer(terminator,1);if(terminator)ok=false;
    std::string queue;
    if(encode){if(!PIC_LogicalQueueBytes(queue,false,true))return false;bytes+=queue;}
    else {
        if(!ok||at>bytes.size())return false;
        queue=bytes.substr(at);
        if(!PIC_LogicalQueueBytes(queue,false,false,prepared?&prepared->queue:nullptr))return false;
    }
    if(!ok)return false;
    if(!encode && prepared){
        prepared->controllers[0]=controllers[0];prepared->controllers[1]=controllers[1];
        prepared->ticks=ticks;prepared->irq=irq;prepared->pending=pending;prepared->lag=lag;
        for(unsigned i=0;i<4;++i)prepared->policies[i]=config[i];
        prepared->delay=PIC_irq_delay_ns;
        for(unsigned i=0;i<16;++i)prepared->hacks[i]=PIC_IRQ_hax[i];
        for(const auto *ticker=firstticker;ticker;ticker=ticker->next)
            prepared->tickers.emplace_back(ticker,reinterpret_cast<void*>(ticker->handler));
    } else if(!encode && install){
        PIC_LogicalStage stage;
        if(!PIC_LogicalBytes(bytes,false,false,&stage))return false;
        return stage.commit();
    }
    return true;
}
// PIC logical component record end



//#include <windows.h>
uint16_t PIC_State_FindEvent( Bitu addr ) {
	int size;

	size = sizeof(pic_state_event_table) / sizeof(void *);
	for( int lcv=0; lcv<size; lcv++ ) {
		if( addr == (Bitu) (pic_state_event_table[lcv]) ) return lcv;
	}


	// ERROR!! (place debug breakpoint here)
	//MessageBox(0,"PIC - State FindEvent",0,0);
	return 0xffff;
}


uint16_t PIC_State_FindTimer( Bitu addr ) {
	int size;

	size = sizeof(pic_state_timer_table) / sizeof(void *);
	for( int lcv=0; lcv<size; lcv++ ) {
		if( addr == (Bitu) (pic_state_timer_table[lcv]) ) return lcv;
	}


	// ERROR!! (place debug breakpoint here)
	//MessageBox(0,"PIC - State FindTimer",0,0);
	return 0xffff;
}


Bitu PIC_State_IndexEvent( uint16_t index ) {
	if( index == 0xffff ) return 0;

	return (Bitu) (pic_state_event_table[index]);
}


Bitu PIC_State_IndexTimer( uint16_t index ) {
	if( index == 0xffff ) return 0;

	return (Bitu) (pic_state_timer_table[index]);
}

//save state support
void *PIC_IRQCheckDelayed_PIC_Event = (void*)((uintptr_t)PIC_IRQCheckDelayed);

namespace
{
class SerializePic : public SerializeGlobalPOD
{
public:
		SerializePic() : SerializeGlobalPOD("Pic")
    {}
    uint32_t fileSchema() const override {return 3;}
    bool describeFileMachine(SaveState::FileMachineDescription &description) const override {
        // First model is the IBM AT cascaded pair, not a silent description
        // of PC-98's sparse ports or XT's alternative NMI mask owner.
        if(IS_PC98_ARCH || !enable_slave_pic || master_cascade_irq!=2)return false;
        SaveState::FileMachineOwner owner;
        owner.instance="pic0";owner.model="dosbox-x.at-8259-pair";
        owner.model_schema=1;owner.hardware=true;
        auto policy=[&](const char *name,bool enabled) {
            SaveState::FileMachineValue value;value.name=name;
            value.type=SaveState::FileMachineValue::Type::boolean;value.number=enabled;
            owner.configuration.push_back(value);
        };
        policy("ignore_cascade_in_service",ignore_cascade_in_service);
        policy("never_mark_cascade_in_service",never_mark_cascade_in_service);
        policy("slave_enabled",enable_slave_pic);
        policy("xt_nmi_mask",enable_pc_xt_nmi_mask);
        auto number=[&](const std::string &name,uint64_t n) {
            SaveState::FileMachineValue value;value.name=name;
            value.type=SaveState::FileMachineValue::Type::unsigned_integer;value.number=n;
            owner.configuration.push_back(value);
        };
        number("irq_delay_ns",PIC_irq_delay_ns);
        for(unsigned irq=0;irq<16;++irq)number("irq_hack_"+std::to_string(irq),PIC_IRQ_hax[irq]);
        std::sort(owner.configuration.begin(),owner.configuration.end(),
                  [](const SaveState::FileMachineValue &a,const SaveState::FileMachineValue &b){return a.name<b.name;});
        description.owners.push_back(std::move(owner));
        description.resources.push_back({"pic0","port",0x20,2});
        description.resources.push_back({"pic0","port",0xa0,2});
        description.bindings.push_back({"pic0","Pic","","pic0",fileSchema()});
        return true;
    }

    void getFileBytes(std::ostream &out) override {
        std::string bytes;
        if(!PIC_LogicalBytes(bytes,false,true)){out.setstate(std::ios::failbit);return;}
        out.write(bytes.data(),bytes.size());
    }
    bool validateFileBytes(const std::string &bytes) const override {
        std::string copy=bytes;return PIC_LogicalBytes(copy,false,false);
    }
    bool installFileBytes(const std::string &bytes) override {
        std::string copy=bytes;return PIC_LogicalBytes(copy,true,false);
    }
    std::unique_ptr<SaveState::FileInstallStage> prepareFileInstall(const std::string &bytes) override {
        auto stage=std::unique_ptr<PIC_LogicalStage>(new PIC_LogicalStage);
        std::string copy=bytes;
        if(!PIC_LogicalBytes(copy,false,false,stage.get()))return {};
        return std::unique_ptr<SaveState::FileInstallStage>(stage.release());
    }
    const char *fileStateRejection() const override {
        const char *reason=PIC_CheckpointQueueRejection();
        if(*reason)return reason;
        if(machine!=MCH_VGA)return "pic_runtime_profile_mismatch";
        std::string bytes;
        if(!PIC_LogicalBytes(bytes,false,true) || !PIC_LogicalBytes(bytes,false,false))
            return "pic_logical_state_rejected";
        return "";
    }


private:
    void getBytes(std::ostream& stream) override
    {
				uint16_t pic_free_idx, pic_next_idx;
				uint16_t pic_next_ptr[PIC_QUEUESIZE];

				TickerBlock *ticker_ptr;
				uint16_t ticker_size;
				uint16_t ticker_handler_idx;


				for( int lcv=0; lcv<PIC_QUEUESIZE; lcv++ ) {
					Bitu pic_addr;

					pic_addr = (Bitu) pic_queue.entries[lcv].next;
					pic_next_ptr[lcv] = 0xffff;

					for( int lcv2=0; lcv2<PIC_QUEUESIZE; lcv2++ ) {
						if( pic_addr == (Bitu) &pic_queue.entries[lcv2] ) {
							pic_next_ptr[lcv] = lcv2;
							break;
						}
					}
				}


				ticker_size = 0;
				ticker_ptr = firstticker;
				while( ticker_ptr != NULL ) {
					ticker_ptr = ticker_ptr->next;
					ticker_size++;
				}

				// ***************************************************
				// ***************************************************
				// ***************************************************

        SerializeGlobalPOD::getBytes(stream);


				// - data
        stream.write(reinterpret_cast<const char*>(&PIC_Ticks), sizeof(PIC_Ticks) );
        stream.write(reinterpret_cast<const char*>(&PIC_IRQCheck), sizeof(PIC_IRQCheck) );
        stream.write(reinterpret_cast<const char*>(&PIC_IRQCheckPending), sizeof(PIC_IRQCheckPending) );

				// - data structs
        stream.write(reinterpret_cast<const char*>(&pics), sizeof(pics) );


				pic_free_idx = 0xffff;
				pic_next_idx = 0xffff;
				for( int lcv=0; lcv<PIC_QUEUESIZE; lcv++ ) {
					uint16_t event_idx;

					// - data
					/* Serialize .index as a fixed 8-byte double, not the raw
					 * pic_tickindex_t (long double) bytes — MSVC has
					 * sizeof(long double)==8 while MinGW has 16, so writing the
					 * raw bytes makes the savestate file incompatible across
					 * toolchains. Runtime keeps long double. */
					double index_d = (double)pic_queue.entries[lcv].index;
					stream.write(reinterpret_cast<const char*>(&index_d), sizeof(index_d) );
					stream.write(reinterpret_cast<const char*>(&pic_queue.entries[lcv].value), sizeof(pic_queue.entries[lcv].value) );

					// - function ptr
					event_idx = PIC_State_FindEvent( (Bitu) (pic_queue.entries[lcv].pic_event) );
					stream.write(reinterpret_cast<const char*>(&event_idx), sizeof(event_idx) );

					// - reloc ptr
					stream.write(reinterpret_cast<const char*>(&pic_next_ptr[lcv]), sizeof(pic_next_ptr[lcv]) );


					if( &pic_queue.entries[lcv] == pic_queue.free_entry ) pic_free_idx = lcv;
					if( &pic_queue.entries[lcv] == pic_queue.next_entry ) pic_next_idx = lcv;
				}

				// - reloc ptrs
        stream.write(reinterpret_cast<const char*>(&pic_free_idx), sizeof(pic_free_idx) );
        stream.write(reinterpret_cast<const char*>(&pic_next_idx), sizeof(pic_next_idx) );


				// - data
        stream.write(reinterpret_cast<const char*>(&InEventService), sizeof(InEventService) );
        {
            double srv_lag_d = (double)srv_lag; /* fixed-width on disk; see PICEntry.index above */
            stream.write(reinterpret_cast<const char*>(&srv_lag_d), sizeof(srv_lag_d) );
        }


				// - reloc ptr
        stream.write(reinterpret_cast<const char*>(&ticker_size), sizeof(ticker_size) );

				ticker_ptr = firstticker;
				for( int lcv=0; lcv<ticker_size; lcv++ ) {
					// - function ptr
					ticker_handler_idx = PIC_State_FindTimer( (Bitu) (ticker_ptr->handler) );
					stream.write(reinterpret_cast<const char*>(&ticker_handler_idx), sizeof(ticker_handler_idx) );

					// - reloc new ptr (leave alone)
					//stream.write(reinterpret_cast<const char*>(&ticker_ptr->next), sizeof(ticker_ptr->next) );

					ticker_ptr = ticker_ptr->next;
				}


				// - system (leave alone)
        //stream.write(reinterpret_cast<const char*>(&PIC_benchstart), sizeof(PIC_benchstart) );
        //stream.write(reinterpret_cast<const char*>(&PIC_tickstart), sizeof(PIC_tickstart) );

				// - static (leave alone)
				//test->saveState(stream);
		}

    void setBytes(std::istream& stream) override
    {
				uint16_t free_idx, next_idx;
				uint16_t ticker_size;


        SerializeGlobalPOD::setBytes(stream);


				// - data
        stream.read(reinterpret_cast<char*>(&PIC_Ticks), sizeof(PIC_Ticks) );
        stream.read(reinterpret_cast<char*>(&PIC_IRQCheck), sizeof(PIC_IRQCheck) );
        stream.read(reinterpret_cast<char*>(&PIC_IRQCheckPending), sizeof(PIC_IRQCheckPending) );

				// - data structs
        stream.read(reinterpret_cast<char*>(&pics), sizeof(pics) );


				for( int lcv=0; lcv<PIC_QUEUESIZE; lcv++ ) {
					uint16_t event_idx, next_idx;

					// - data
					/* Read .index as fixed 8-byte double (see save side). */
					double index_d = 0.0;
					stream.read(reinterpret_cast<char*>(&index_d), sizeof(index_d) );
					pic_queue.entries[lcv].index = (pic_tickindex_t)index_d;
					stream.read(reinterpret_cast<char*>(&pic_queue.entries[lcv].value), sizeof(pic_queue.entries[lcv].value) );


					// - function ptr
					stream.read(reinterpret_cast<char*>(&event_idx), sizeof(event_idx) );
					pic_queue.entries[lcv].pic_event = (PIC_EventHandler) PIC_State_IndexEvent( event_idx );


					// - reloc ptr
					stream.read(reinterpret_cast<char*>(&next_idx), sizeof(next_idx) );

					pic_queue.entries[lcv].next = NULL;
					if( next_idx != 0xffff )
						pic_queue.entries[lcv].next = &pic_queue.entries[next_idx];
				}

				// - reloc ptrs
        stream.read(reinterpret_cast<char*>(&free_idx), sizeof(free_idx) );
        stream.read(reinterpret_cast<char*>(&next_idx), sizeof(next_idx) );

				pic_queue.free_entry = NULL;
				if( free_idx != 0xffff )
					pic_queue.free_entry = &pic_queue.entries[free_idx];

				pic_queue.next_entry = NULL;
				if( next_idx != 0xffff )
					pic_queue.next_entry = &pic_queue.entries[next_idx];


				// - data
        stream.read(reinterpret_cast<char*>(&InEventService), sizeof(InEventService) );
        {
            double srv_lag_d = 0.0; /* fixed-width on disk; see PICEntry.index above */
            stream.read(reinterpret_cast<char*>(&srv_lag_d), sizeof(srv_lag_d) );
            srv_lag = (pic_tickindex_t)srv_lag_d;
        }


				// 1- wipe old data
				// 2- insert new data
				while( firstticker != NULL ) {
					TickerBlock *ticker_ptr;

					ticker_ptr = firstticker;
					firstticker = firstticker->next;

					delete ticker_ptr;
				}


				// - reloc ptr
        stream.read(reinterpret_cast<char*>(&ticker_size), sizeof(ticker_size) );

				firstticker = NULL;
				if( ticker_size ) {
					TickerBlock *ticker_ptr;

					for( int lcv = 0; lcv<ticker_size; lcv++ ) {
						uint16_t ticker_idx;

						if( lcv == 0 ) {
							ticker_ptr = new TickerBlock;
							firstticker = ticker_ptr;
						}
						else {
							ticker_ptr->next = new TickerBlock;
							ticker_ptr = ticker_ptr->next;
						}


						// - function ptr
						stream.read(reinterpret_cast<char*>(&ticker_idx), sizeof(ticker_idx) );
						ticker_ptr->handler = (TIMER_TickHandler) PIC_State_IndexTimer( ticker_idx );

						// - reloc new ptr (linked list)
						ticker_ptr->next = NULL;
					}
				}


				// - system (leave alone)
        //stream.read(reinterpret_cast<char*>(&PIC_benchstart), sizeof(PIC_benchstart) );
        //stream.read(reinterpret_cast<char*>(&PIC_tickstart), sizeof(PIC_tickstart) );

				// - static (leave alone)
				//test->loadState(stream);

				// the PC-98 bus mouse tick goes by the interrupt enable its own state restored
				// (it loads before this), not by whatever tick the queue above held
				if (IS_PC98_ARCH) PC98_Mouse_RestoreTick();
    }
} dummy;
}


// Stable strict IO02 handler identities; no native pointers enter archive.
void IO_CheckpointRegistry_src_hardware_pic_cpp(std::vector<std::pair<IO_ReadHandler*,uint16_t>> &reads,
        std::vector<std::pair<IO_WriteHandler*,uint16_t>> &writes) {
    reads.push_back({read_data,18});
    reads.push_back({read_command,19});
    writes.push_back({write_data,20});
    writes.push_back({write_command,21});
}
