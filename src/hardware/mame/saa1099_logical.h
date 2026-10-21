// Member implementation included after native tables. Stage before any mutation;
// stream identity/base device clock are destination configuration, never wire data.
bool saa1099_device::LogicalBytes(std::string &bytes,bool install,bool encode) {
    auto next=*this;size_t at=0;bool ok=true;
    auto integer=[&](uint64_t &v,unsigned width){
        if(encode)for(unsigned j=0;j<width;++j)bytes.push_back(char(v>>(8*j)));
        else {if(at+width>bytes.size()){ok=false;return;}v=0;
            for(unsigned j=0;j<width;++j)v|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);
            at+=width;}
    };
    auto field=[&](auto &value,unsigned width,uint64_t max){
        uint64_t v=encode?uint64_t(value):0;integer(v,width);if(v>max)ok=false;
        if(!encode)value=static_cast<typename std::remove_reference<decltype(value)>::type>(v);
    };
    auto real=[&](double &v,bool nonnegative){
        static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559,"SAA binary64");
        uint64_t bits=0;if(encode)memcpy(&bits,&v,8);integer(bits,8);
        if(!encode)memcpy(&v,&bits,8);if(!std::isfinite(v)||(nonnegative&&v<0))ok=false;
    };
    if(encode)bytes="SA01";
    else {if(bytes.size()<4||bytes.compare(0,4,"SA01"))return false;at=4;}
    field(next.sample_rate,4,UINT32_MAX);real(next.m_sample_rate,true);
    field(next.m_master_clock,4,INT32_MAX);
    if(next.sample_rate!=sample_rate || next.m_sample_rate!=m_sample_rate ||
       next.m_master_clock!=m_master_clock || m_master_clock!=int(clock()) ||
       !m_stream || m_sample_rate<=0)return false;
    // Native synthesis computes ((2*clock/512)<<octave) in signed int.
    // Check its configuration domain before deriving the largest cached tone.
    if(m_master_clock<=0 || uint64_t(m_master_clock)*2>INT32_MAX ||
       (uint64_t(m_master_clock)*2/512)>uint64_t(INT32_MAX>>7))return false;
    const double maximum_frequency=double((uint64_t(m_master_clock)*2/512)<<7)/256.0;
    auto phase_valid=[&](double counter,double frequency,double maximum){
        // Constructors/reset start at zero; each sample subtracts frequency,
        // then adds sample_rate until nonnegative. At observable boundaries
        // the phase is in [0, sample_rate], never an arbitrary finite real.
        return counter>=0 && counter<=m_sample_rate && frequency<=maximum;
    };
    for(unsigned i=0;i<2;++i){
        field(next.m_noise_params[i],1,3);field(next.m_env_enable[i],1,128);
        field(next.m_env_reverse_right[i],1,1);field(next.m_env_mode[i],1,7);
        field(next.m_env_bits[i],1,16);field(next.m_env_clock[i],1,32);
        field(next.m_env_step[i],1,63);
        if((next.m_env_enable[i]!=0&&next.m_env_enable[i]!=128)||
           (next.m_env_bits[i]!=0&&next.m_env_bits[i]!=16)||
           (next.m_env_clock[i]!=0&&next.m_env_clock[i]!=32))ok=false;
    }
    field(next.m_all_ch_enable,1,1);field(next.m_sync_state,1,2);
    if(next.m_sync_state!=0&&next.m_sync_state!=2)ok=false;
    field(next.m_selected_reg,1,31);
    for(unsigned i=0;i<6;++i){auto &c=next.m_channels[i];
        field(c.frequency,1,255);field(c.freq_enable,1,1u<<i);
        field(c.noise_enable,1,1u<<i);field(c.octave,1,7);
        if((c.freq_enable!=0&&c.freq_enable!=int(1u<<i))||
           (c.noise_enable!=0&&c.noise_enable!=int(1u<<i)))ok=false;
        for(auto &v:c.amplitude){field(v,2,32767);bool found=false;
            for(auto allowed:amplitude_lookup)if(v==allowed)found=true;
            if(!found)ok=false;}
        for(auto &v:c.envelope)field(v,1,16);
        real(c.counter,false);real(c.freq,true);field(c.level,1,1);
        if(!phase_valid(c.counter,c.freq,maximum_frequency))ok=false;
    }
    for(auto &n:next.m_noise){real(n.counter,false);real(n.freq,true);field(n.level,4,UINT32_MAX);
        if(!phase_valid(n.counter,n.freq,std::max(maximum_frequency,m_master_clock/128.0)))ok=false;}
    if(!ok||(!encode&&at!=bytes.size()))return false;
    if(!encode&&install){
        // No stream allocation/update, register replay or host pointer replacement.
        for(unsigned i=0;i<2;++i){
            m_noise_params[i]=next.m_noise_params[i];m_env_enable[i]=next.m_env_enable[i];
            m_env_reverse_right[i]=next.m_env_reverse_right[i];m_env_mode[i]=next.m_env_mode[i];
            m_env_bits[i]=next.m_env_bits[i];m_env_clock[i]=next.m_env_clock[i];
            m_env_step[i]=next.m_env_step[i];m_noise[i]=next.m_noise[i];
        }
        for(unsigned i=0;i<6;++i)m_channels[i]=next.m_channels[i];
        m_all_ch_enable=next.m_all_ch_enable;m_sync_state=next.m_sync_state;
        m_selected_reg=next.m_selected_reg;
    }
    return true;
}
