// Native DAC timing, ADPCM predictor and guest mixer register subrecord only.
// No channel callbacks, host volume update or event scheduling occurs here.
static bool SB_SampleLogicalBytes(SB_INFO &card,std::string &bytes,bool install,bool encode)
{
    static_assert(sizeof(double)==8,"SB sample record requires binary64");
    auto next=card;
    size_t at=4;bool ok=true;
    if(encode)bytes="SS01";
    else if(bytes.size()<4 || bytes.compare(0,4,"SS01"))return false;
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
    auto real=[&](double &value){
        uint64_t bits=0;if(encode)memcpy(&bits,&value,8);
        field(bits,8,UINT64_MAX);
        if(!encode)memcpy(&value,&bits,8);
        if(!std::isfinite(value))ok=false;
    };
    uint16_t last=encode?uint16_t(next.dac.last):0;field(last,2,UINT16_MAX);
    if(!encode)next.dac.last=last<=INT16_MAX?int16_t(last):int16_t(int32_t(last)-65536);
    field(next.dac.last_direct_dac,1,255);real(next.dac.dac_t);real(next.dac.dac_pt);
    field(next.adpcm.reference,1,255);field(next.adpcm.stepsize,1,255);
    field(next.adpcm.haveref,1,1);
    auto &m=next.mixer;
    field(m.index,1,255);
    for(auto pair:{m.dac,m.fm,m.cda,m.master,m.lin})for(unsigned i=0;i<2;++i)field(pair[i],1,255);
    field(m.mic,1,255);field(m.stereo,1,1);field(m.enabled,1,1);
    field(m.filter_bypass,1,1);field(m.sbpro_stereo,1,1);
    for(auto &v:m.unhandled)field(v,1,255);
    for(auto &v:m.ess_id_str)field(v,1,255);
    field(m.ess_id_str_pos,1,3);
    if(!ok || (!encode && at!=bytes.size()))return false;
    if(!encode && install){card.dac=next.dac;card.adpcm=next.adpcm;card.mixer=m;}
    return true;
}
