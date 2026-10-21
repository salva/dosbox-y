// Atomic composition of native SB records. Mixer channel and card identity remain
// destination-owned. Event/callback/profile qualification is a separate obligation.
static bool SB_LogicalBytes(SB_INFO &card,std::string &bytes,bool install,bool encode)
{
    using Codec=bool (*)(SB_INFO &,std::string &,bool,bool);
    const Codec codecs[]={SB_ControlLogicalBytes,SB_DSPLogicalBytes,
        SB_DMALogicalBytes,SB_SampleLogicalBytes,SB_AuxLogicalBytes,SB_ClockLogicalBytes};
    auto next=card;size_t at=4;
    std::string output="SB01";
    if(!encode && (bytes.size()<4 || bytes.compare(0,4,"SB01")))return false;
    for(auto codec:codecs){
        std::string part;
        if(encode){
            if(!codec(next,part,false,true) || part.size()>UINT32_MAX)return false;
            const uint32_t size=uint32_t(part.size());
            for(unsigned j=0;j<4;++j)output.push_back(char(size>>(8*j)));
            output+=part;
        }else{
            if(at>bytes.size() || bytes.size()-at<4)return false;
            uint32_t size=0;
            for(unsigned j=0;j<4;++j)size|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*j);
            if(size>bytes.size()-at)return false;
            part=bytes.substr(at,size);at+=size;
            if(!codec(next,part,true,false))return false;
        }
    }
    if(!encode && at!=bytes.size())return false;
    if(encode)bytes.swap(output);
    else if(install)card=next;
    return true;
}
