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

#include "dosbox.h"
#include "inout.h"
#include "mixer.h"
#include "mixer_logical.h"
#include "cms_state.h"
#include "mem.h"
#include "hardware.h"
#include "setup.h"
#include "support.h"
#include "pic.h"
#include <cstring>
#include <math.h>

#include "mame/emu.h"
#include "mame/saa1099.h"

#define MASTER_CLOCK 7159090	//ISA clock / 2

//My mixer channel
static MixerChannel * cms_chan;
//Timer to disable the channel after a while
static uint32_t lastWriteTicks;
static uint32_t cmsBase;
static saa1099_device* device[2];

static void write_cms(Bitu port, Bitu val, Bitu /* iolen */) {
	if(cms_chan && (!cms_chan->enabled)) cms_chan->Enable(true);
	lastWriteTicks = (uint32_t)PIC_Ticks;
	switch ( port - cmsBase ) {
	case 1:
		device[0]->control_w(0, 0, (u8)val);
		break;
	case 0:
		device[0]->data_w(0, 0, (u8)val);
		break;
	case 3:
		device[1]->control_w(0, 0, (u8)val);
		break;
	case 2:
		device[1]->data_w(0, 0, (u8)val);
		break;
	}
}

static void CMS_CallBack(Bitu len) {
	enum {
		BUFFER_SIZE = 2048
	};

	if ( len > BUFFER_SIZE )
		return;

	if ( cms_chan ) {

		//Have there been 10 seconds of no commands, disable channel
		if ( lastWriteTicks + 10000 < PIC_Ticks ) {
			cms_chan->Enable( false );
			return;
		}
		int32_t result[BUFFER_SIZE][2];
		int16_t work[2][BUFFER_SIZE];
		int16_t* buffers[2] = { work[0], work[1] };
		device_sound_interface::sound_stream stream;
		device[0]->sound_stream_update(stream, nullptr, buffers, (int)len);
		for (Bitu i = 0; i < len; i++) {
			result[i][0] = work[0][i];
			result[i][1] = work[1][i];
		}
		device[1]->sound_stream_update(stream, nullptr, buffers, (int)len);
		for (Bitu i = 0; i < len; i++) {
			result[i][0] += work[0][i];
			result[i][1] += work[1][i];
		}
		cms_chan->AddSamples_s32( len, result[0] );
	}
}

// The Gameblaster detection
static uint8_t cms_detect_register = 0xff;

static void write_cms_detect(Bitu port, Bitu val, Bitu /* iolen */) {
	switch ( port - cmsBase ) {
	case 0x6:
	case 0x7:
		cms_detect_register = (uint8_t)val;
		break;
	}
}

static Bitu read_cms_detect(Bitu port, Bitu /* iolen */) {
	uint8_t retval = 0xff;
	switch ( port - cmsBase ) {
	case 0x4:
		retval = 0x7f;
		break;
	case 0xa:
	case 0xb:
		retval = cms_detect_register;
		break;
	}
	return retval;
}


class CMS:public Module_base {
private:
	IO_WriteHandleObject WriteHandler;
	IO_WriteHandleObject DetWriteHandler;
	IO_ReadHandleObject DetReadHandler;
	MixerObject MixerChan;

public:
    bool standalone=false;
	CMS(Section* configuration):Module_base(configuration) {
		Section_prop * section = static_cast<Section_prop *>(configuration);
		Bitu sampleRate = (Bitu)section->Get_int( "oplrate" );
		cmsBase = (uint32_t)section->Get_hex("sbbase");
		WriteHandler.Install( cmsBase, write_cms, IO_MB, 4 );

		// A standalone Gameblaster has a magic chip on it which is
		// sometimes used for detection.
		const char * sbtype=section->Get_string("sbtype");
		if (!strcasecmp(sbtype,"gb")) {
            standalone=true;
			DetWriteHandler.Install( cmsBase + 4, write_cms_detect, IO_MB, 12 );
			DetReadHandler.Install(cmsBase,read_cms_detect,IO_MB,16);
		}

		/* Register the Mixer CallBack */
		cms_chan = MixerChan.Install(CMS_CallBack,sampleRate,"CMS");

		lastWriteTicks = (uint32_t)PIC_Ticks;

		machine_config config;
		device[0] = new saa1099_device(config, "", nullptr, MASTER_CLOCK);
		device[1] = new saa1099_device(config, "", nullptr, MASTER_CLOCK);

		// Necessary for correct pitch, reevaluate if MAME sound source is updated.
		device[0]->sample_rate = sampleRate;
		device[1]->sample_rate = sampleRate;

		device[0]->device_start();
		device[1]->device_start();
	}

	~CMS() {
		cms_chan = nullptr;
		delete device[0];
		delete device[1];
	}
};


static CMS* test = NULL;

// Observational installed-device inventory; no payload qualification.
bool CMS_CheckpointAbsent() { return test==nullptr; }

   
void CMS_Init(Section* sec) {
    if (test == NULL)
    	test = new CMS(sec);
}
void CMS_ShutDown(Section* sec) {
    (void)sec;//UNUSED
    if (test) {
        delete test;
        test = NULL;
    }
}

// save state support
// Compose both logical chips and destination-owned channel before mutation.
bool CMS_LogicalBytes(std::string &bytes,bool install,bool encode) {
    if(!test || !cms_chan || !device[0] || !device[1])return false;
    std::string chips[2],channel;
    uint32_t ticks=lastWriteTicks;uint8_t detect=cms_detect_register;
    if(encode){
        if(!device[0]->LogicalBytes(chips[0],false,true) ||
           !device[1]->LogicalBytes(chips[1],false,true) ||
           !MIXER_ChannelLogicalBytes(*cms_chan,channel,false,true))return false;
        bytes="CM01";
        auto word=[&](uint32_t v){for(unsigned j=0;j<4;++j)bytes.push_back(char(v>>(8*j)));};
        word(cmsBase);word(ticks);bytes.push_back(char(detect));
        for(auto &chip:chips){word(uint32_t(chip.size()));bytes+=chip;}
        bytes+=channel;return true;
    }
    if(bytes.size()<13 || bytes.compare(0,4,"CM01"))return false;
    size_t at=4;
    auto word=[&](uint32_t &v){if(bytes.size()-at<4)return false;
        v=0;for(unsigned j=0;j<4;++j)v|=uint32_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);
        at+=4;return true;};
    uint32_t base=0;if(!word(base)||base!=cmsBase||!word(ticks))return false;
    detect=static_cast<unsigned char>(bytes[at++]);
    for(auto &chip:chips){uint32_t length=0;if(!word(length)||length>bytes.size()-at)return false;
        chip=bytes.substr(at,length);at+=length;}
    channel=bytes.substr(at);MixerChannel staged=*cms_chan;
    if(!device[0]->LogicalBytes(chips[0],false,false) ||
       !device[1]->LogicalBytes(chips[1],false,false) ||
       !MIXER_ChannelLogicalBytes(staged,channel,true,false))return false;
    if(install){
        if(!device[0]->LogicalBytes(chips[0],true,false) ||
           !device[1]->LogicalBytes(chips[1],true,false))return false;
        *cms_chan=staged;lastWriteTicks=ticks;cms_detect_register=detect;
    }
    return true;
}

// Active-only public record: an absent lifecycle is not an empty profile.
bool CMS_FileRecord(std::string &bytes,bool install,bool encode) {
    if(machine!=MCH_VGA || !test || cmsBase>0xfff0)return false;
    for(unsigned j=0;j<4;++j)
        if(io_writehandlers[0][cmsBase+j]!=write_cms)return false;
    if(test->standalone){
        for(unsigned j=4;j<16;++j)
            if(io_writehandlers[0][cmsBase+j]!=write_cms_detect)return false;
        for(unsigned j=0;j<16;++j)
            if(io_readhandlers[0][cmsBase+j]!=read_cms_detect)return false;
    }
    if(encode){
        std::string payload;if(!CMS_LogicalBytes(payload,false,true))return false;
        bytes="CF01";bytes.push_back(test->standalone?1:0);bytes+=payload;return true;
    }
    if(bytes.size()<5 || bytes.compare(0,4,"CF01") ||
       static_cast<unsigned char>(bytes[4])!=(test->standalone?1:0))return false;
    auto payload=bytes.substr(5);return CMS_LogicalBytes(payload,install,false);
}

void POD_Save_Gameblaster( std::ostream& stream )
{
	const char pod_name[32] = "CMS";

    if( stream.fail() ) return;
    if( !test ) return;
    if( !cms_chan ) return;

    WRITE_POD( &pod_name, pod_name );

    //*******************************************
    //*******************************************
    //*******************************************

    // - pure data
    WRITE_POD( &lastWriteTicks, lastWriteTicks );
    WRITE_POD( &cmsBase, cmsBase );
    WRITE_POD( &cms_detect_register, cms_detect_register );

    //************************************************
    //************************************************
    //************************************************

    for (int i=0; i<2; i++) {
        device[i]->SaveState(stream);
    }

    cms_chan->SaveState(stream);
}


void POD_Load_Gameblaster( std::istream& stream )
{
	char pod_name[32] = {0};

	if( stream.fail() ) return;
	if( !test ) return;
	if( !cms_chan ) return;


	// error checking
	READ_POD( &pod_name, pod_name );
	if( strcmp( pod_name, "CMS" ) ) {
		stream.clear( std::istream::failbit | std::istream::badbit );
		return;
	}

	//*******************************************
	//*******************************************
	//*******************************************

    // - pure data
    READ_POD( &lastWriteTicks, lastWriteTicks );
    READ_POD( &cmsBase, cmsBase );
    READ_POD( &cms_detect_register, cms_detect_register );

	//************************************************
	//************************************************
	//************************************************

    for (int i=0; i<2; i++) {
        device[i]->LoadState(stream);
   }

	cms_chan->LoadState(stream);
}
