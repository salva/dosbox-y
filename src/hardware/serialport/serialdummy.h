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


#ifndef INCLUDEGUARD_SERIALDUMMY_H
#define INCLUDEGUARD_SERIALDUMMY_H

#include "serialport.h"

//#define CHECKIT_TESTPLUG

class CSerialDummy : public CSerial {
public:
	CSerialDummy(Bitu id, CommandLine* cmd);
	virtual ~CSerialDummy();
    bool checkpointUpperEvent(uint16_t event) const override {
        return event==SERIAL_TX_EVENT || event==SERIAL_THR_EVENT;
    }
    bool checkpointBackend(std::string &out) const override {
#ifdef CHECKIT_TESTPLUG
        // The optional testplug has separate loopbackdata history, not the
        // production dummy backend's empty contribution.
        return false;
#else
        out="DU01";return true;
#endif
    }
    bool restoreCheckpointBackend(const std::string &bytes,bool) override {
#ifdef CHECKIT_TESTPLUG
        return false;
#else
        return bytes=="DU01";
#endif
    }


    bool prepareCheckpointBackend(const std::string &bytes,std::function<bool()> &commit) override {
        if(!restoreCheckpointBackend(bytes,false))return false;
        // Dummy backend has no mutable data, host resources or replay step.
        commit=[](){return true;};return true;
    }

	void setRTSDTR(bool rts, bool dtr) override;
	void setRTS(bool val) override;
	void setDTR(bool val) override;

	void updatePortConfig(double, uint8_t lcr) override;
	void updateMSR() override;
	void transmitByte(uint8_t val, bool first) override;
	void setBreak(bool value) override;
	void handleUpperEvent(uint16_t type) override;

#ifdef CHECKIT_TESTPLUG
	uint8_t loopbackdata;
#endif

};

#endif // INCLUDEGUARD
