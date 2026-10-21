// SB configuration/runtime controls only. Clocks and event bindings are separate.
static bool SB_ControlLogicalBytes(SB_INFO &card,std::string &bytes,bool install,bool encode)
{
    auto next=card;size_t at=4;bool ok=true;
    if(encode)bytes="SC01";
    else if(bytes.size()<4 || bytes.compare(0,4,"SC01"))return false;
    auto field=[&](auto &value,unsigned width,uint64_t maximum){
        uint64_t v=encode?uint64_t(value):0;
        if(encode){for(unsigned j=0;j<width;++j)bytes.push_back(char(v>>(8*j)));}
        else {
            if(at>bytes.size() || bytes.size()-at<width){ok=false;return;}
            for(unsigned j=0;j<width;++j)v|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*j);
        }
        if(v>maximum)ok=false;
        if(!encode)value=static_cast<typename std::remove_reference<decltype(value)>::type>(v);
    };
    auto signed32=[&](int &value){
        uint32_t v=encode?uint32_t(value):0;field(v,4,UINT32_MAX);
        if(!encode)value=v<=INT32_MAX?int32_t(v):int32_t(-1-int64_t(UINT32_MAX-v));
    };
    field(next.freq,8,uint64_t(~Bitu(0)));
    field(next.dma_dac_srcrate,8,uint64_t(~Bitu(0)));
    field(next.freq_derived_from_tc,1,1);
    field(next.def_enable_speaker,1,1);
    field(next.enable_asp,1,1);
    field(next.speaker,1,1);
    field(next.midi,1,1);
    field(next.vibra,1,1);
    field(next.emit_blaster_var,1,1);
    field(next.sbpro_stereo_bit_strict_mode,1,1);
    field(next.sample_rate_limits,1,1);
    field(next.single_sample_dma,1,1);
    field(next.directdac_warn_speaker_off,1,1);
    field(next.dma_dac_mode,1,1);
    field(next.goldplay,1,1);
    field(next.goldplay_stereo,1,1);
    field(next.write_status_must_return_7f,1,1);
    field(next.busy_cycle_always,1,1);
    field(next.ess_playback_mode,1,1);
    field(next.no_filtering,1,1);
    field(next.cms,1,1);
    field(next.ess_extended_mode,1,1);
    field(next.timeconst,1,255);
    field(next.sc400_cfg,1,255);
    field(next.time_constant,1,255);
    field(next.sc400_dsp_major,1,255);
    field(next.sc400_dsp_minor,1,255);
    field(next.sc400_jumper_status_1,1,255);
    field(next.sc400_jumper_status_2,1,255);
    field(next.mode,1,MODE_DMA_REQUIRE_IRQ_ACK);
    field(next.type,1,SBT_16);
    field(next.subtype,1,SBST_201);
    field(next.reveal_sc_type,1,RSC_SC400);
    field(next.ess_type,1,ESS_1688);
    field(next.hw.base,8,uint64_t(~Bitu(0)));
    field(next.hw.irq,8,uint64_t(~Bitu(0)));
    field(next.hw.dma8,1,255);
    field(next.hw.dma16,1,255);
    field(next.hw.sb_io_alias,1,1);
    signed32(next.min_dma_user);
    signed32(next.busy_cycle_hz);
    signed32(next.busy_cycle_duty_percent);
    signed32(next.busy_cycle_io_hack);
    if(!ok || (!encode && at!=bytes.size()))return false;
    if(!encode && install){
        card.freq=next.freq;
        card.dma_dac_srcrate=next.dma_dac_srcrate;
        card.freq_derived_from_tc=next.freq_derived_from_tc;
        card.def_enable_speaker=next.def_enable_speaker;
        card.enable_asp=next.enable_asp;
        card.speaker=next.speaker;
        card.midi=next.midi;
        card.vibra=next.vibra;
        card.emit_blaster_var=next.emit_blaster_var;
        card.sbpro_stereo_bit_strict_mode=next.sbpro_stereo_bit_strict_mode;
        card.sample_rate_limits=next.sample_rate_limits;
        card.single_sample_dma=next.single_sample_dma;
        card.directdac_warn_speaker_off=next.directdac_warn_speaker_off;
        card.dma_dac_mode=next.dma_dac_mode;
        card.goldplay=next.goldplay;
        card.goldplay_stereo=next.goldplay_stereo;
        card.write_status_must_return_7f=next.write_status_must_return_7f;
        card.busy_cycle_always=next.busy_cycle_always;
        card.ess_playback_mode=next.ess_playback_mode;
        card.no_filtering=next.no_filtering;
        card.cms=next.cms;
        card.ess_extended_mode=next.ess_extended_mode;
        card.timeconst=next.timeconst;
        card.sc400_cfg=next.sc400_cfg;
        card.time_constant=next.time_constant;
        card.sc400_dsp_major=next.sc400_dsp_major;
        card.sc400_dsp_minor=next.sc400_dsp_minor;
        card.sc400_jumper_status_1=next.sc400_jumper_status_1;
        card.sc400_jumper_status_2=next.sc400_jumper_status_2;
        card.mode=next.mode;
        card.type=next.type;
        card.subtype=next.subtype;
        card.reveal_sc_type=next.reveal_sc_type;
        card.ess_type=next.ess_type;
        card.hw.base=next.hw.base;
        card.hw.irq=next.hw.irq;
        card.hw.dma8=next.hw.dma8;
        card.hw.dma16=next.hw.dma16;
        card.hw.sb_io_alias=next.hw.sb_io_alias;
        card.min_dma_user=next.min_dma_user;
        card.busy_cycle_hz=next.busy_cycle_hz;
        card.busy_cycle_duty_percent=next.busy_cycle_duty_percent;
        card.busy_cycle_io_hack=next.busy_cycle_io_hack;
    }
    return true;
}
