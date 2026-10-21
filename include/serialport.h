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


#ifndef DOSBOX_SERIALPORT_H
#define DOSBOX_SERIALPORT_H

#include <string>
#include <functional>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include "inout.h"
#include "programs.h"

// set this to 1 for serial debugging in release mode
#define SERIAL_DBG_FORCED 1

#if (C_DEBUG || SERIAL_DBG_FORCED)
#define SERIAL_DEBUG 1
#endif

#if SERIAL_DEBUG
#include "hardware.h"
#endif

// Serial port interface 

class MyFifo {
public:
	MyFifo(Bitu maxsize_) {
		maxsize=size=maxsize_;
		pos=used=0;
		data=new uint8_t[size];
	}
	~MyFifo() {
		if (data != NULL) {
			delete[] data;
			data = NULL;
		}
	}
    // Logical FIFO order, independent of allocation/ring position. Empty reads
    // return the retained head byte, so that byte is state even when used==0.
    bool checkpoint(std::string &out) const {
        if(!size || size>maxsize || size>255 || pos>=size || used>size)return false;
        std::string bytes("SF01",4);
        bytes.push_back(char(size));bytes.push_back(char(used));
        const Bitu count=used?used:1;
        for(Bitu i=0;i<count;++i)bytes.push_back(char(data[(pos+i)%size]));
        out.swap(bytes);return true;
    }
    bool restoreCheckpoint(const std::string &bytes,bool apply,std::function<bool()> *prepared=nullptr) {
        if(bytes.size()<7 || bytes.compare(0,4,"SF01"))return false;
        const Bitu saved_size=uint8_t(bytes[4]),saved_used=uint8_t(bytes[5]);
        if(!saved_size || saved_size>maxsize || saved_used>saved_size ||
           bytes.size()!=6+(saved_used?saved_used:1))return false;
        if(!apply && !prepared)return true;
        std::array<uint8_t,255> staged{};
        for(Bitu i=0;i<(saved_used?saved_used:1);++i)staged[i]=uint8_t(bytes[6+i]);
        auto *binding=data;const auto capacity=maxsize;
        auto commit=[=](){
            if(data!=binding || maxsize!=capacity)return false;
            for(Bitu i=0;i<(saved_used?saved_used:1);++i)data[i]=staged[i];
            size=saved_size;used=saved_used;pos=0;return true;
        };
        if(prepared)*prepared=std::move(commit);else return commit();
        return true;
    }
	INLINE Bitu getFree(void) {
		return size-used;
	}
	bool isEmpty() {
		return used==0;
	}
	bool isFull() {
		return (size-used)==0;
	}

	INLINE Bitu getUsage(void) {
		return used;
	}
	void setSize(Bitu newsize)
	{
		size=newsize;
		pos=used=0;
	}
	void clear(void) {
		pos=used=0;
		data[0]=0;
	}

	bool addb(uint8_t _val) {
		Bitu where=pos+used;
		if (where>=size) where-=size;
		if(used>=size) {
			// overwrite last byte
			if(where==0) where=size-1;
			else where--;
			data[where]=_val;
			return false;
		}
		data[where]=_val;
		used++;
		return true;
	}
	uint8_t getb() {
		if (!used) return data[pos];
		Bitu where=pos;
		used--;
		if(used) pos++;
		if (pos>=size) pos-=size;
		return data[where];
	}
	uint8_t getTop() {
		Bitu where=pos+used;
		if (where>=size) where-=size;
		if(used>=size) {
			if(where==0) where=size-1;
			else where--;
		}
		return data[where];
	}

	uint8_t probeByte() {
		return data[pos];
	}
private:
	uint8_t * data;
	Bitu maxsize,size,pos,used;
};

enum SerialTypesE {
	SERIAL_TYPE_DISABLED = 0,
	SERIAL_TYPE_DUMMY,
	SERIAL_TYPE_LOG,
	SERIAL_TYPE_FILE,
	SERIAL_TYPE_MOUSE,
#if C_DIRECTSERIAL
	SERIAL_TYPE_DIRECT_SERIAL,
#endif
#if C_MODEM
	SERIAL_TYPE_MODEM,
	SERIAL_TYPE_NULL_MODEM,
#endif
	SERIAL_TYPE_COUNT
};

class CSerial {
public:

#if SERIAL_DEBUG
	FILE * debugfp;
	bool dbg_modemcontrol; // RTS,CTS,DTR,DSR,RI,CD
	bool dbg_serialtraffic;
	bool dbg_register;
	bool dbg_interrupt;
	bool dbg_aux;
	void log_ser(bool active, char const* format,...);
#endif

	double baud_multiplier = 1;

	static bool getBituSubstring(const char* name,Bitu* data, CommandLine* cmd);

	bool InstallationSuccessful;// check after constructing. If
								// something was wrong, delete it right away.

	// Constructor takes com port number (0-3)
	CSerial(Bitu id, CommandLine* cmd);
	
	virtual ~CSerial();
		
	IO_ReadHandleObject ReadHandler[8];
	IO_WriteHandleObject WriteHandler[8];

	float bytetime; // how long a byte takes to transmit/receive in milliseconds
	void changeLineProperties();
	Bitu idnumber;

	void setEvent(uint16_t type, float duration);
	void removeEvent(uint16_t type);
	void handleEvent(uint16_t type);
	virtual void handleUpperEvent(uint16_t type)=0;
    // Backend-owned logical contribution. Unsupported backends refuse; common
    // UART state alone is never a complete serial port checkpoint.
    virtual bool checkpointBackend(std::string &) const {return false;}
    virtual bool restoreCheckpointBackend(const std::string &,bool) {return false;}
    virtual bool prepareCheckpointBackend(const std::string &,std::function<bool()> &) {return false;}
    bool checkpointPort(std::string &out) const {
        std::string core,backend;
        if(!checkpointCore(core) || !checkpointBackend(backend) ||
           core.size()>UINT32_MAX)return false;
        std::string bytes("SP01",4);
        for(unsigned i=0;i<4;++i)bytes.push_back(char(uint32_t(core.size())>>(8*i)));
        bytes+=core;bytes+=backend;out.swap(bytes);return true;
    }
    bool restoreCheckpointPort(const std::string &bytes,bool apply,std::function<bool()> *prepared=nullptr) {
        if(bytes.size()<8 || bytes.compare(0,4,"SP01"))return false;
        uint32_t size=0;
        for(unsigned i=0;i<4;++i)size|=uint32_t(uint8_t(bytes[4+i]))<<(8*i);
        if(size>bytes.size()-8)return false;
        const auto core=bytes.substr(8,size),backend=bytes.substr(8+size);
        if(!restoreCheckpointCore(core,false) ||
           !restoreCheckpointBackend(backend,false))return false;
        if(!apply && !prepared)return true;
        std::function<bool()> core_commit,backend_commit;
        if(!restoreCheckpointCore(core,false,&core_commit) ||
           !prepareCheckpointBackend(backend,backend_commit))return false;
        auto commit=[=](){
            if(!core_commit())return false;
            return backend_commit();
        };
        if(prepared)*prepared=std::move(commit);else return commit();
        return true;
    }

	
	// defines for event type
#define SERIAL_TX_LOOPBACK_EVENT 0
#define SERIAL_THR_LOOPBACK_EVENT 1
#define SERIAL_ERRMSG_EVENT 2

#define SERIAL_TX_EVENT 3
#define SERIAL_RX_EVENT 4
#define SERIAL_POLLING_EVENT 5
#define SERIAL_THR_EVENT 6
#define SERIAL_RX_TIMEOUT_EVENT 7

#define	SERIAL_BASE_EVENT_COUNT 7

    // Upper-event namespace belongs to the backend, not the PIC codec.
    virtual bool checkpointUpperEvent(uint16_t) const {return false;}
    bool checkpointEvent(uint16_t event) const {
        switch(event){
        case SERIAL_TX_LOOPBACK_EVENT:case SERIAL_THR_LOOPBACK_EVENT:
        case SERIAL_ERRMSG_EVENT:case SERIAL_RX_TIMEOUT_EVENT:return true;
        default:return checkpointUpperEvent(event);
        }
    }

#define COMNUMBER idnumber+1

	Bitu irq;
	
	// CSerial requests an update of the input lines
	virtual void updateMSR()=0;

	// Control lines from peripheral to serial port
	bool getDTR();
	bool getRTS();

	bool getRI();
	bool getCD();
	bool getDSR();
	bool getCTS();

	void setRI(bool value);
	void setDSR(bool value);
	void setCD(bool value);
	void setCTS(bool value);

	// From serial port to peripheral
	// set output lines
	virtual void setRTSDTR(bool rts, bool dtr)=0;
	virtual void setRTS(bool val)=0;
	virtual void setDTR(bool val)=0;

	// Register access
	void Write_THR(uint8_t data);
	void Write_IER(uint8_t data);
	void Write_FCR(uint8_t data);
	void Write_LCR(uint8_t data);
	void Write_MCR(uint8_t data);
	// Really old hardware seems to have the delta part of this register writable
	void Write_MSR(uint8_t val);
	void Write_SPR(uint8_t data);
	void Write_reserved(uint8_t data, uint8_t address);

	Bitu Read_RHR();
	Bitu Read_IER();
	Bitu Read_ISR();
	Bitu Read_LCR();
	Bitu Read_MCR();
	Bitu Read_LSR();
	Bitu Read_MSR();
	Bitu Read_SPR();
	
	// If a byte comes from loopback or peripheral, put it in here.
	void receiveByte(uint8_t data);
	void receiveByteEx(uint8_t data, uint8_t error);

	// depratched
	// connected device checks, if port can receive data:
	bool CanReceiveByte();
	
	// when THR was shifted to TX
	void ByteTransmitting();
	
	// When done sending, notify here
	void ByteTransmitted();

	// Transmit byte to peripheral
	virtual void transmitByte(uint8_t val, bool first)=0;

	// switch break state to the passed value
	virtual void setBreak(bool value)=0;
	
	// change baud rate, number of bits, parity, word length all at once
	virtual void updatePortConfig(double baudrate, uint8_t lcr)=0;
	
	void Init_Registers();
	
	bool Putchar(uint8_t data, bool wait_dsr, bool wait_cts, Bitu timeout);
	bool Getchar(uint8_t* data, uint8_t* lsr, bool wait_dsr, Bitu timeout);

	// What type of port is this?
	SerialTypesE serialType = SERIAL_TYPE_DISABLED;

	// How was it created?
	std::string commandLineString = "";

	DOS_Device* mydosdevice;

	void registerDOSDevice();
	void unregisterDOSDevice();

private:

	// I used this spec: st16c450v420.pdf

	void ComputeInterrupts();
	
	// a sub-interrupt is triggered
	void rise(uint8_t priority);

	// clears the pending sub-interrupt
	void clear(uint8_t priority);
	
	#define ERROR_PRIORITY 4	// overrun, parity error, frame error, break
	#define RX_PRIORITY 1		// a byte has been received
	#define TX_PRIORITY 2		// tx buffer has become empty
	#define MSR_PRIORITY 8		// CRS, DSR, RI, DCD change 
	#define TIMEOUT_PRIORITY 0x10
	#define NONE_PRIORITY 0

	uint8_t waiting_interrupts;	// these are on, but maybe not enabled
	
	// 16C550
	//				read/write		name

	uint16_t baud_divider;
	#define RHR_OFFSET 0	// r Receive Holding Register, also LSB of Divisor Latch (r/w)
							// Data: whole byte
	#define THR_OFFSET 0	// w Transmit Holding Register
							// Data: whole byte
	uint8_t IER;	//	r/w		Interrupt Enable Register, also MSB of Divisor Latch
	#define IER_OFFSET 1

	bool irq_active;
				
	#define RHR_INT_Enable_MASK				0x1
	#define THR_INT_Enable_MASK				0x2
	#define Receive_Line_INT_Enable_MASK	0x4
	#define Modem_Status_INT_Enable_MASK	0x8

	uint8_t ISR;	//	r				Interrupt Status Register
	#define ISR_OFFSET 2

	#define ISR_CLEAR_VAL 0x1
	#define ISR_FIFOTIMEOUT_VAL 0xc
	#define ISR_ERROR_VAL 0x6
	#define ISR_RX_VAL 0x4
	#define ISR_TX_VAL 0x2
	#define ISR_MSR_VAL 0x0
public:	
	uint8_t LCR;	//	r/w				Line Control Register
private:
	#define LCR_OFFSET 3
						// bit0: word length bit0
						// bit1: word length bit1
						// bit2: stop bits
						// bit3: parity enable
						// bit4: even parity
						// bit5: set parity
						// bit6: set break
						// bit7: divisor latch enable

	
	#define	LCR_BREAK_MASK 0x40
	#define LCR_DIVISOR_Enable_MASK 0x80
	#define LCR_PORTCONFIG_MASK 0x3F
	
	#define LCR_PARITY_NONE		0x0
	#define LCR_PARITY_ODD		0x8
	#define LCR_PARITY_EVEN		0x18
	#define LCR_PARITY_MARK		0x28
	#define LCR_PARITY_SPACE	0x38

	#define LCR_DATABITS_5		0x0
	#define LCR_DATABITS_6		0x1
	#define LCR_DATABITS_7		0x2
	#define LCR_DATABITS_8		0x3

	#define LCR_STOPBITS_1		0x0
	#define LCR_STOPBITS_MORE_THAN_1 0x4

	// Modem Control Register
	// r/w				
	#define MCR_OFFSET 4
	bool dtr;			// bit0: DTR
	bool rts;			// bit1: RTS
	bool op1;			// bit2: OP1
	bool op2;			// bit3: OP2
	bool loopback;		// bit4: loop back enable

	#define MCR_DTR_MASK 0x1
	#define MCR_RTS_MASK 0x2	
	#define MCR_OP1_MASK 0x4	
	#define MCR_OP2_MASK 0x8
	#define MCR_LOOPBACK_Enable_MASK 0x10
public:	
	uint8_t LSR;	//	r				Line Status Register
private:

	#define LSR_OFFSET 5

	#define LSR_RX_DATA_READY_MASK 0x1
	#define LSR_OVERRUN_ERROR_MASK 0x2
	#define LSR_PARITY_ERROR_MASK 0x4
	#define LSR_FRAMING_ERROR_MASK 0x8
	#define LSR_RX_BREAK_MASK 0x10
	#define LSR_TX_HOLDING_EMPTY_MASK 0x20
	#define LSR_TX_EMPTY_MASK 0x40

	#define LSR_ERROR_MASK 0x1e

	// error printing
	bool errormsg_pending;
	Bitu framingErrors;
	Bitu parityErrors;
	Bitu overrunErrors;
	Bitu txOverrunErrors;
	Bitu overrunIF0;
	Bitu breakErrors;


	// Modem Status Register
	//	r
	#define MSR_OFFSET 6
	bool d_cts;			// bit0: deltaCTS
	bool d_dsr;			// bit1: deltaDSR
	bool d_ri;			// bit2: deltaRI
	bool d_cd;			// bit3: deltaCD
	bool cts;			// bit4: CTS
	bool dsr;			// bit5: DSR
	bool ri;			// bit6: RI
	bool cd;			// bit7: CD
	
	#define MSR_delta_MASK 0xf
	#define MSR_LINE_MASK 0xf0

	#define MSR_dCTS_MASK 0x1
	#define MSR_dDSR_MASK 0x2
	#define MSR_dRI_MASK 0x4
	#define MSR_dCD_MASK 0x8
	#define MSR_CTS_MASK 0x10
	#define MSR_DSR_MASK 0x20
	#define MSR_RI_MASK 0x40
	#define MSR_CD_MASK 0x80

	uint8_t SPR;	//	r/w				Scratchpad Register
	#define SPR_OFFSET 7


	// For loopback purposes...
	uint8_t loopback_data;
	void transmitLoopbackByte(uint8_t val, bool value);

	// 16C550 (FIFO)
	public: // todo remove
	MyFifo* rxfifo;
	private:
	MyFifo* txfifo;
	MyFifo* errorfifo;
public:
    // Common UART core only: timing/events and backend state must be joined by
    // the eventual strict owner before this can qualify a machine checkpoint.
    bool checkpointCore(std::string &out) const {
        std::string latches,queues,timing,diagnostics;
        if(!checkpointLatches(latches) || !checkpointQueues(queues) || !checkpointTiming(timing) || !checkpointDiagnostics(diagnostics))return false;
        std::string bytes("SC03",4);bytes+=diagnostics;bytes+=timing;bytes+=latches;bytes+=queues;
        out.swap(bytes);return true;
    }
    bool restoreCheckpointCore(const std::string &bytes,bool apply,std::function<bool()> *prepared=nullptr) {
        if(bytes.size()<104 || bytes.compare(0,4,"SC03"))return false;
        const auto diagnostics=bytes.substr(4,53),timing=bytes.substr(57,16),
            latches=bytes.substr(73,31),queues=bytes.substr(104);
        if(!restoreCheckpointDiagnostics(diagnostics,false) || !restoreCheckpointTiming(timing,false) || !restoreCheckpointLatches(latches,false) ||
           !restoreCheckpointQueues(queues,false))return false;
        if(!apply && !prepared)return true;
        std::function<bool()> commits[4];
        if(!restoreCheckpointQueues(queues,false,&commits[0]) ||
           !restoreCheckpointLatches(latches,false,&commits[1]) ||
           !restoreCheckpointTiming(timing,false,&commits[2]) ||
           !restoreCheckpointDiagnostics(diagnostics,false,&commits[3]))return false;
        auto commit=[=](){
            for(const auto &child:commits)if(!child())return false;
            return true;
        };
        if(prepared)*prepared=std::move(commit);else return commit();
        return true;
    }
    // These counters and the pending latch control whether a later error
    // schedules a diagnostic event. Preserve history; do not emit a log now.
    bool checkpointDiagnostics(std::string &out) const {
        std::string bytes("SD01",4);bytes.push_back(errormsg_pending?1:0);
        const Bitu counters[]={framingErrors,parityErrors,overrunErrors,
            txOverrunErrors,overrunIF0,breakErrors};
        for(auto value:counters)for(unsigned i=0;i<8;++i)
            bytes.push_back(char(uint64_t(value)>>(8*i)));
        out.swap(bytes);return true;
    }
    bool restoreCheckpointDiagnostics(const std::string &bytes,bool apply,std::function<bool()> *prepared=nullptr) {
        if(bytes.size()!=53 || bytes.compare(0,4,"SD01") || uint8_t(bytes[4])>1)return false;
        Bitu values[6];
        for(unsigned n=0;n<6;++n){uint64_t value=0;
            for(unsigned i=0;i<8;++i)value|=uint64_t(uint8_t(bytes[5+n*8+i]))<<(8*i);
            if(value>uint64_t(std::numeric_limits<Bitu>::max()))return false;
            values[n]=Bitu(value);
        }
        if(!apply && !prepared)return true;
        const bool pending=bytes[4]!=0;
        auto commit=[=](){
            Bitu *counters[]={&framingErrors,&parityErrors,&overrunErrors,
                &txOverrunErrors,&overrunIF0,&breakErrors};
            for(unsigned n=0;n<6;++n)*counters[n]=values[n];
            errormsg_pending=pending;return true;
        };
        if(prepared)*prepared=std::move(commit);else return commit();
        return true;
    }
    // Preserve effective floating timing, not a recomputation via register I/O:
    // baud_multiplier may be assigned after a backend initialized bytetime.
    bool checkpointTiming(std::string &out) const {
        static_assert(sizeof(float)==4 && sizeof(double)==8 &&
            std::numeric_limits<float>::is_iec559 && std::numeric_limits<double>::is_iec559,
            "UART timing codec requires IEEE binary32/binary64");
        if(!std::isfinite(bytetime) || bytetime<0 ||
           !std::isfinite(baud_multiplier) || baud_multiplier<=0)return false;
        uint32_t ticks;uint64_t multiplier;
        std::memcpy(&ticks,&bytetime,4);std::memcpy(&multiplier,&baud_multiplier,8);
        std::string bytes("ST01",4);
        for(unsigned i=0;i<4;++i)bytes.push_back(char(ticks>>(8*i)));
        for(unsigned i=0;i<8;++i)bytes.push_back(char(multiplier>>(8*i)));
        out.swap(bytes);return true;
    }
    bool restoreCheckpointTiming(const std::string &bytes,bool apply,std::function<bool()> *prepared=nullptr) {
        if(bytes.size()!=16 || bytes.compare(0,4,"ST01"))return false;
        uint32_t ticks=0;uint64_t multiplier=0;
        for(unsigned i=0;i<4;++i)ticks|=uint32_t(uint8_t(bytes[4+i]))<<(8*i);
        for(unsigned i=0;i<8;++i)multiplier|=uint64_t(uint8_t(bytes[8+i]))<<(8*i);
        float next_time;double next_multiplier;
        std::memcpy(&next_time,&ticks,4);std::memcpy(&next_multiplier,&multiplier,8);
        if(!std::isfinite(next_time) || next_time<0 ||
           !std::isfinite(next_multiplier) || next_multiplier<=0)return false;
        auto commit=[=](){bytetime=next_time;baud_multiplier=next_multiplier;return true;};
        if(prepared)*prepared=std::move(commit);else if(apply)return commit();
        return true;
    }
    // Register/latch history is assigned directly, never replayed through I/O.
    // Timing, PIC delivery and derived backend state remain separate owners.
    bool checkpointLatches(std::string &out) const {
        if(errors_in_fifo>16 || rx_interrupt_threshold>16)return false;
        std::string bytes("SL01",4);
        bytes.push_back(char(baud_divider));bytes.push_back(char(baud_divider>>8));
        const uint8_t values[]={waiting_interrupts,IER,ISR,LCR,LSR,SPR,
            loopback_data,FCR,uint8_t(errors_in_fifo),uint8_t(rx_interrupt_threshold)};
        for(auto value:values)bytes.push_back(char(value));
        const bool flags[]={irq_active,dtr,rts,op1,op2,loopback,
            d_cts,d_dsr,d_ri,d_cd,cts,dsr,ri,cd,sync_guardtime};
        for(bool flag:flags)bytes.push_back(flag?1:0);
        out.swap(bytes);return true;
    }
    bool restoreCheckpointLatches(const std::string &bytes,bool apply,std::function<bool()> *prepared=nullptr) {
        if(bytes.size()!=31 || bytes.compare(0,4,"SL01") ||
           uint8_t(bytes[14])>16 || uint8_t(bytes[15])>16)return false;
        for(size_t i=16;i<31;++i)if(uint8_t(bytes[i])>1)return false;
        if(!apply && !prepared)return true;
        const uint16_t divider=uint16_t(uint8_t(bytes[4]))|(uint16_t(uint8_t(bytes[5]))<<8);
        std::array<uint8_t,10> values{};std::array<bool,15> bits{};
        for(unsigned i=0;i<10;++i)values[i]=uint8_t(bytes[6+i]);
        for(unsigned i=0;i<15;++i)bits[i]=bytes[16+i]!=0;
        auto commit=[=](){
            baud_divider=divider;
            uint8_t *targets[]={&waiting_interrupts,&IER,&ISR,&LCR,&LSR,&SPR,&loopback_data,&FCR};
            for(unsigned i=0;i<8;++i)*targets[i]=values[i];
            errors_in_fifo=values[8];rx_interrupt_threshold=values[9];
            bool *flags[]={&irq_active,&dtr,&rts,&op1,&op2,&loopback,
                &d_cts,&d_dsr,&d_ri,&d_cd,&cts,&dsr,&ri,&cd,&sync_guardtime};
            for(unsigned i=0;i<15;++i)*flags[i]=bits[i];
            return true;
        };
        if(prepared)*prepared=std::move(commit);else return commit();
        return true;
    }
    // Joined admission prevents a bad final queue from partially replacing RX/TX.
    bool checkpointQueues(std::string &out) const {
        if(!rxfifo || !txfifo || !errorfifo)return false;
        std::string parts[3];
        if(!rxfifo->checkpoint(parts[0]) || !txfifo->checkpoint(parts[1]) ||
           !errorfifo->checkpoint(parts[2]))return false;
        std::string bytes("SQ01",4);
        for(const auto &part:parts){
            if(part.size()>255)return false;
            bytes.push_back(char(part.size()));bytes+=part;
        }
        out.swap(bytes);return true;
    }
    bool restoreCheckpointQueues(const std::string &bytes,bool apply,std::function<bool()> *prepared=nullptr) {
        if(!rxfifo || !txfifo || !errorfifo || bytes.size()<4 ||
           bytes.compare(0,4,"SQ01"))return false;
        MyFifo *queues[]={rxfifo,txfifo,errorfifo};
        std::string parts[3];size_t at=4;
        for(unsigned i=0;i<3;++i){
            if(at==bytes.size())return false;
            const size_t length=uint8_t(bytes[at++]);
            if(length>bytes.size()-at)return false;
            parts[i]=bytes.substr(at,length);at+=length;
            if(!queues[i]->restoreCheckpoint(parts[i],false))return false;
        }
        if(at!=bytes.size())return false;
        if(apply || prepared){
            std::function<bool()> commits[3];
            for(unsigned i=0;i<3;++i)if(!queues[i]->restoreCheckpoint(parts[i],false,&commits[i]))return false;
            auto commit=[=](){
                if(rxfifo!=queues[0] || txfifo!=queues[1] || errorfifo!=queues[2])return false;
                for(const auto &child:commits)if(!child())return false;
                return true;
            };
            if(prepared)*prepared=std::move(commit);else return commit();
        }
        return true;
    }
private:

	Bitu errors_in_fifo;
	Bitu rx_interrupt_threshold;
	Bitu fifosize;
	uint8_t FCR;
	bool sync_guardtime;
	#define FIFO_STATUS_ACTIVE 0xc0 // FIFO is active AND works ;)
	#define FIFO_ERROR 0x80
	#define FCR_ACTIVATE 0x01
	#define FCR_CLEAR_RX 0x02
	#define FCR_CLEAR_TX 0x04
	#define FCR_OFFSET 2
	#define FIFO_FLOWCONTROL 0x20
};

extern CSerial* serialports[];
const uint8_t serial_defaultirq[] = { 4, 3, 4, 3, 0, 0, 0, 0, 0 };
const uint16_t serial_defaultaddr[] = {0x3f8,0x2f8,0x3e8,0x2e8,0,0,0,0,0};
const char* const serial_comname[]={"COM1","COM2","COM3","COM4","COM5","COM6","COM7","COM8","COM9"};

// the COM devices

class device_COM : public DOS_Device {
public:
	// Creates a COM device that communicates with the num-th parallel port, i.e. is LPTnum
	device_COM(class CSerial* sc);
	virtual ~device_COM();
	bool Read(uint8_t * data,uint16_t * size) override;
	bool Write(const uint8_t * data,uint16_t * size) override;
	bool Seek(uint32_t * pos,uint32_t type) override;
	bool Close() override;
	uint16_t GetInformation(void) override;
private:
	friend bool SERIAL_CheckpointDeviceIdentity(const DOS_Device *, unsigned &);
	CSerial* sclass;
};

#endif

// Resolve native DOS wrapper to its included serial owner; not state readiness.
bool SERIAL_CheckpointDeviceIdentity(const DOS_Device *, unsigned &);
