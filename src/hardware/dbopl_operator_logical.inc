#include <memory>
// DO01: operator-owned logical synthesis state. No native object bytes.
// Included inside DBOPL, after native wave/envelope table definitions.
bool Operator::LogicalBytes(std::string &bytes,bool install,bool encode) {
    Operator next=*this;
    unsigned wave=8;
    if(encode){
        if(!waveBase)wave=8;
        else for(unsigned j=0;j<8;++j)if(waveBase==WaveTable+WaveBaseTable[j] &&
            waveMask==WaveMaskTable[j] && waveStart==(uint32_t(WaveStartTable[j])<<WAVE_SH)){wave=j;break;}
        if(waveBase && wave==8)return false;
        bytes="DO01";bytes.push_back(char(wave));
    } else {
        if(bytes.size()!=80 || bytes.compare(0,4,"DO01"))return false;
        wave=static_cast<unsigned char>(bytes[4]);if(wave>8)return false;
    }
    size_t at=5;
    auto word=[&](uint32_t value){
        if(encode){for(unsigned j=0;j<4;++j)bytes.push_back(char(value>>(8*j)));return value;}
        uint32_t result=0;for(unsigned j=0;j<4;++j)result|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*j);
        return result;
    };
    next.waveMask=word(next.waveMask);
    next.waveStart=word(next.waveStart);
    next.waveIndex=word(next.waveIndex);
    next.waveAdd=word(next.waveAdd);
    next.waveCurrent=word(next.waveCurrent);
    next.chanData=word(next.chanData);
    next.freqMul=word(next.freqMul);
    next.vibrato=word(next.vibrato);
    {auto value=word(uint32_t(next.sustainLevel));if(value>INT32_MAX)return false;next.sustainLevel=int32_t(value);}
    {auto value=word(uint32_t(next.totalLevel));if(value>INT32_MAX)return false;next.totalLevel=int32_t(value);}
    next.currentLevel=word(next.currentLevel);
    {auto value=word(uint32_t(next.volume));if(value>INT32_MAX)return false;next.volume=int32_t(value);}
    next.attackAdd=word(next.attackAdd);
    next.decayAdd=word(next.decayAdd);
    next.releaseAdd=word(next.releaseAdd);
    next.rateIndex=word(next.rateIndex);
    auto byte=[&](uint8_t value){if(encode){bytes.push_back(char(value));return value;}
        return static_cast<uint8_t>(bytes[at++]);};
    next.rateZero=byte(next.rateZero);
    next.keyOn=byte(next.keyOn);
    next.reg20=byte(next.reg20);
    next.reg40=byte(next.reg40);
    next.reg60=byte(next.reg60);
    next.reg80=byte(next.reg80);
    next.regE0=byte(next.regE0);
    next.state=byte(next.state);
    next.tremoloMask=byte(next.tremoloMask);
    next.vibStrength=byte(next.vibStrength);
    next.ksr=byte(next.ksr);
    if(next.state>ATTACK || next.rateIndex>RATE_MASK || next.volume>ENV_MAX ||
       next.sustainLevel>ENV_MAX || next.totalLevel>1023 || next.currentLevel>1023 ||
       next.ksr>31 || next.vibStrength>7 || next.keyOn>3 || next.rateZero>31 ||
       (next.tremoloMask!=0 && next.tremoloMask!=255) ||
       ((next.chanData>>10)&255)>7)return false;
    if(wave==8){if(next.waveMask || next.waveStart || next.state!=OFF)return false;}
    else if(next.waveMask!=WaveMaskTable[wave] ||
        next.waveStart!=(uint32_t(WaveStartTable[wave])<<WAVE_SH))return false;
    if(encode && volHandler!=VolumeHandlerTable[next.state])return false;
    next.volHandler=VolumeHandlerTable[next.state];
    next.waveBase=wave==8?nullptr:WaveTable+WaveBaseTable[wave];
    if(install&&!encode)*this=next;
    return true;
}

// DC02: channel-local state plus both DO01 records. The enclosing Chip must
// validate cross-channel synth topology before admitting a complete payload.
bool Channel::LogicalBytes(std::string &bytes,bool install,bool encode) {
    static const SynthHandler handlers[]={
        &Channel::BlockTemplate<sm2AM>,
        &Channel::BlockTemplate<sm2FM>,
        &Channel::BlockTemplate<sm3AM>,
        &Channel::BlockTemplate<sm3FM>,
        &Channel::BlockTemplate<sm3FMFM>,
        &Channel::BlockTemplate<sm3AMFM>,
        &Channel::BlockTemplate<sm3FMAM>,
        &Channel::BlockTemplate<sm3AMAM>,
        &Channel::BlockTemplate<sm2Percussion>,
        &Channel::BlockTemplate<sm3Percussion>,
    };
    Channel next=*this;unsigned selector=10;
    std::string operators[2];
    if(encode){
        for(unsigned j=0;j<10;++j)if(synthHandler==handlers[j])selector=j;
        if(selector==10)return false;
        for(unsigned j=0;j<2;++j)if(!op[j].LogicalBytes(operators[j],false,true))return false;
        bytes="DC02";bytes.push_back(char(selector));
    } else {
        if(bytes.size()!=184 || bytes.compare(0,4,"DC02"))return false;
        selector=static_cast<unsigned char>(bytes[4]);if(selector>=10)return false;
    }
    size_t at=5;
    auto word=[&](uint32_t value){if(encode){for(unsigned j=0;j<4;++j)bytes.push_back(char(value>>(8*j)));return value;}
        uint32_t v=0;for(unsigned j=0;j<4;++j)v|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*j);return v;};
    next.chanData=word(next.chanData);
    // Preserve signed feedback history without implementation-defined unsigned conversion.
    for(unsigned j=0;j<2;++j){uint32_t value=word(uint32_t(next.old[j]));
        next.old[j]=value<=INT32_MAX?int32_t(value):-1-int32_t(~value);}
    auto byte=[&](uint8_t value){if(encode){bytes.push_back(char(value));return value;}
        return static_cast<uint8_t>(bytes[at++]);};
    next.feedback=byte(next.feedback);next.regB0=byte(next.regB0);next.regC0=byte(next.regC0);
    next.fourMask=byte(next.fourMask);
    auto left=byte(uint8_t(next.maskLeft)),right=byte(uint8_t(next.maskRight));
    // One reserved byte makes framing explicit and is always zero.
    if(byte(0)!=0 || (left!=0 && left!=255) || (right!=0 && right!=255) ||
       next.fourMask!=fourMask || (next.feedback!=31 && (next.feedback<2 || next.feedback>8)) ||
       ((next.chanData>>10)&255)>7)return false;
    next.maskLeft=left?int8_t(-1):int8_t(0);next.maskRight=right?int8_t(-1):int8_t(0);
    if(encode){bytes+=operators[0];bytes+=operators[1];return true;}
    for(unsigned j=0;j<2;++j){operators[j]=bytes.substr(24+80*j,80);
        if(!next.op[j].LogicalBytes(operators[j],true,false))return false;}
    next.synthHandler=handlers[selector];
    if(install)*this=next;
    return true;
}

// DG01: complete DBOPL Chip field ownership, configuration equality and safe
// native channel-walk topology. No Setup/WriteReg/UpdateSynth effects on import.
bool Chip::LogicalBytes(std::string &bytes,bool install,bool encode) {
    Chip next=*this;
    const size_t size=4+1+20+168*4+13+18*184;
    if(encode){bytes="DG01";bytes.push_back(opl3Mode?1:0);}
    else if(bytes.size()!=size || bytes.compare(0,4,"DG01") ||
        static_cast<unsigned char>(bytes[4])!=unsigned(opl3Mode))return false;
    size_t at=5;
    auto word=[&](uint32_t value){if(encode){for(unsigned j=0;j<4;++j)bytes.push_back(char(value>>(8*j)));return value;}
        uint32_t v=0;for(unsigned j=0;j<4;++j)v|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*j);return v;};
    next.lfoCounter=word(next.lfoCounter);
    next.lfoAdd=word(next.lfoAdd);
    next.noiseCounter=word(next.noiseCounter);
    next.noiseAdd=word(next.noiseAdd);
    next.noiseValue=word(next.noiseValue);
    // Tables and increments belong to destination sample-rate configuration.
    if(next.lfoAdd!=lfoAdd || next.noiseAdd!=noiseAdd || !lfoAdd || lfoAdd>=LFO_MAX)return false;
    for(unsigned j=0;j<16;++j)if(word(freqMul[j])!=freqMul[j])return false;
    for(unsigned j=0;j<76;++j)if(word(linearRates[j])!=linearRates[j])return false;
    for(unsigned j=0;j<76;++j)if(word(attackRates[j])!=attackRates[j])return false;
    auto byte=[&](uint8_t value){if(encode){bytes.push_back(char(value));return value;}
        return static_cast<uint8_t>(bytes[at++]);};
    next.reg104=byte(next.reg104);
    next.reg08=byte(next.reg08);
    next.reg04=byte(next.reg04);
    next.regBD=byte(next.regBD);
    next.vibratoIndex=byte(next.vibratoIndex);
    next.tremoloIndex=byte(next.tremoloIndex);
    next.vibratoShift=byte(next.vibratoShift);
    next.tremoloValue=byte(next.tremoloValue);
    next.vibratoStrength=byte(next.vibratoStrength);
    next.tremoloStrength=byte(next.tremoloStrength);
    next.waveFormMask=byte(next.waveFormMask);
    auto sign=byte(uint8_t(vibratoSign)),active=byte(uint8_t(opl3Active));
    if((sign!=0 && sign!=255)||(active!=0 && active!=255))return false;
    next.vibratoSign=sign?int8_t(-1):int8_t(0);next.opl3Active=active?int8_t(-1):int8_t(0);
    if(next.lfoCounter>=LFO_MAX || next.noiseCounter>=(1u<<LFO_SH) ||
       next.noiseValue>0x7fffff || next.vibratoIndex>=32 || next.tremoloIndex>=TREMOLO_TABLE ||
       next.vibratoShift>31 || next.tremoloValue>26 ||
       (next.vibratoStrength!=0 && next.vibratoStrength!=1) ||
       (next.tremoloStrength!=0 && next.tremoloStrength!=2) ||
       (next.waveFormMask!=0 && next.waveFormMask!=7))return false;
    for(unsigned j=0;j<18;++j){std::string channel;
        if(encode){if(!chan[j].LogicalBytes(channel,false,true))return false;bytes+=channel;}
        else {channel=bytes.substr(at,184);at+=184;
            if(!next.chan[j].LogicalBytes(channel,true,false))return false;}}
    // Validate only the walk that the native generator executes. Skipped
    // second halves can legitimately retain earlier handlers after mode changes.
    unsigned end=next.opl3Active?18:9;
    for(unsigned j=0;j<end;){auto h=next.chan[j].synthHandler;unsigned step=1;
        bool four=h==&Channel::BlockTemplate<sm3FMFM> || h==&Channel::BlockTemplate<sm3AMFM> ||
            h==&Channel::BlockTemplate<sm3FMAM> || h==&Channel::BlockTemplate<sm3AMAM>;
        bool percussion=h==&Channel::BlockTemplate<sm2Percussion> || h==&Channel::BlockTemplate<sm3Percussion>;
        if(four){if(!next.opl3Active || !(j==0||j==2||j==4||j==9||j==11||j==13))return false;step=2;}
        if(percussion){if(j!=6)return false;step=3;}
        if(j+step>end)return false;
        j+=step;
    }
    if(install&&!encode){
        lfoCounter=next.lfoCounter;
        lfoAdd=next.lfoAdd;
        noiseCounter=next.noiseCounter;
        noiseAdd=next.noiseAdd;
        noiseValue=next.noiseValue;
        reg104=next.reg104;
        reg08=next.reg08;
        reg04=next.reg04;
        regBD=next.regBD;
        vibratoIndex=next.vibratoIndex;
        tremoloIndex=next.tremoloIndex;
        vibratoShift=next.vibratoShift;
        tremoloValue=next.tremoloValue;
        vibratoStrength=next.vibratoStrength;
        tremoloStrength=next.tremoloStrength;
        waveFormMask=next.waveFormMask;
        vibratoSign=next.vibratoSign;
        opl3Active=next.opl3Active;
        for(unsigned j=0;j<18;++j)chan[j]=next.chan[j];
    }
    return true;
}

// DH01: actual DBOPL Handler plus its destination mixer-channel continuation.
// Both nested owners stage before the single no-yield, allocation-free commit.
bool Handler::ChannelLogicalBytes(MixerChannel &channel,std::string &bytes,bool install,bool encode) {
    return StageChannelLogicalBytes(channel,bytes,install,encode,nullptr);
}
bool Handler::PrepareChannelLogicalBytes(MixerChannel &channel,const std::string &bytes,std::function<bool()> &prepared) {
    auto copy=bytes;return StageChannelLogicalBytes(channel,copy,false,false,&prepared);
}
bool Handler::StageChannelLogicalBytes(MixerChannel &channel,std::string &bytes,bool install,bool encode,std::function<bool()> *prepared) {
    if(encode){
        std::string synthesis,mix;
        if(!chip.LogicalBytes(synthesis,false,true) ||
            !MIXER_ChannelLogicalBytes(channel,mix,false,true))return false;
        bytes="DH01";
        uint32_t length=uint32_t(synthesis.size());
        for(unsigned j=0;j<4;++j)bytes.push_back(char(length>>(8*j)));
        bytes+=synthesis;bytes+=mix;return true;
    }
    if(bytes.size()<8 || bytes.compare(0,4,"DH01"))return false;
    uint32_t length=0;
    for(unsigned j=0;j<4;++j)length|=uint32_t(static_cast<unsigned char>(bytes[4+j]))<<(8*j);
    if(length>bytes.size()-8)return false;
    auto synthesis=bytes.substr(8,length),mix=bytes.substr(8+length);
    Chip staged=chip;MixerChannel staged_channel=channel;
    if(!staged.LogicalBytes(synthesis,true,false) ||
        !MIXER_ChannelLogicalBytes(staged_channel,mix,true,false))return false;
    if(install || prepared){
        auto state=std::make_shared<Chip>(staged);
        auto mix_state=std::make_shared<MixerChannel>(staged_channel);
        const auto binding=channel.handler;const auto link=channel.next;const auto name=channel.name;
        auto commit=[this,&channel,state,mix_state,binding,link,name](){
            const auto &staged=*state;const auto &staged_channel=*mix_state;
            if(channel.handler!=binding || channel.next!=link || channel.name!=name ||
               chip.opl3Mode!=staged.opl3Mode || chip.lfoAdd!=staged.lfoAdd ||
               chip.noiseAdd!=staged.noiseAdd)return false;
            for(unsigned j=0;j<16;++j)if(chip.freqMul[j]!=staged.freqMul[j])return false;
            for(unsigned j=0;j<76;++j)if(chip.linearRates[j]!=staged.linearRates[j] ||
                chip.attackRates[j]!=staged.attackRates[j])return false;

        // Chip contains one const destination-mode member; all other members
        // are scalar/array state. Swap each mutable field, preserving identity.
        chip.lfoCounter=staged.lfoCounter;
        chip.lfoAdd=staged.lfoAdd;
        chip.noiseCounter=staged.noiseCounter;
        chip.noiseAdd=staged.noiseAdd;
        chip.noiseValue=staged.noiseValue;
        chip.reg104=staged.reg104;
        chip.reg08=staged.reg08;
        chip.reg04=staged.reg04;
        chip.regBD=staged.regBD;
        chip.vibratoIndex=staged.vibratoIndex;
        chip.tremoloIndex=staged.tremoloIndex;
        chip.vibratoSign=staged.vibratoSign;
        chip.vibratoShift=staged.vibratoShift;
        chip.tremoloValue=staged.tremoloValue;
        chip.vibratoStrength=staged.vibratoStrength;
        chip.tremoloStrength=staged.tremoloStrength;
        chip.waveFormMask=staged.waveFormMask;
        chip.opl3Active=staged.opl3Active;
        for(unsigned j=0;j<18;++j)chip.chan[j]=staged.chan[j];
        // Rate tables were checked equal, never overwritten.
        channel=staged_channel;
            return true;
        };
        if(prepared)*prepared=std::move(commit);else return commit();
    }
    return true;
}
