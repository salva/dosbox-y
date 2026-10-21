// Included after SB_INFO. DMA transfer subrecord, not a full SB file record.
// Destination channel identities are resolved through the installed DMA owner;
// no pointer or callback bytes cross the record boundary.
static bool SB_DMALogicalBytes(SB_INFO &card,std::string &bytes,bool install,bool encode)
{
    auto next=card;
    auto &d=next.dma;
    size_t at=4;
    bool ok=true;
    if(encode)bytes="SM01";
    else if(bytes.size()<4 || bytes.compare(0,4,"SM01"))return false;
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
    field(d.recording,1,1);field(d.stereo,1,1);field(d.sign,1,1);
    field(d.autoinit,1,1);field(d.force_autoinit,1,1);
    field(d.mode_assigned,1,DSP_DMA_16_ALIASED);field(d.mode,1,DSP_DMA_16_ALIASED);
    // Native-width integers have fixed-width encodings; narrower destinations
    // reject overflow before installing any state.
    const uint64_t limit=uint64_t(~Bitu(0));
    field(d.rate,8,limit);field(d.mul,8,limit);
    field(d.total,8,limit);field(d.left,8,limit);field(d.min,8,limit);
    field(d.start,8,UINT64_MAX);field(d.bits,8,limit);
    field(d.remain_size,8,1);
    uint8_t channel=255;
    if(encode && d.chan){
        for(uint8_t i=0;i<8;++i)if(GetDMAChannel(i)==d.chan){channel=i;break;}
        if(channel==255)return false;
    }
    field(channel,1,255);
    if(channel!=255 && channel>=8)return false;
    auto *resolved=channel==255?nullptr:GetDMAChannel(channel);
    if(channel!=255 && !resolved)return false;
    // The union is consumed as 16-bit samples only in these two modes.
    // Otherwise preserve its byte representation, including inactive scratch.
    if(d.mode==DSP_DMA_16 || d.mode==DSP_DMA_16_ALIASED){
        for(auto &sample:d.buf.b16){
            uint16_t v=encode?uint16_t(sample):0;field(v,2,UINT16_MAX);
            if(!encode)sample=v<=INT16_MAX?int16_t(v):int16_t(int32_t(v)-65536);
        }
    } else {
        auto *raw=reinterpret_cast<unsigned char*>(&d.buf);
        for(size_t i=0;i<sizeof(d.buf);++i)field(raw[i],1,255);
    }
    if(!ok || (!encode && at!=bytes.size()))return false;
    if(!encode && install){d.chan=resolved;card.dma=d;}
    return true;
}
