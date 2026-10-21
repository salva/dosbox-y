// Included after SB_INFO. DSP command/FIFO/IRQ subrecord only, not a complete
// SB record: DMA, DAC, mixer, configuration and event bindings remain separate.
static bool SB_DSPLogicalBytes(SB_INFO &card,std::string &bytes,bool install,bool encode)
{
    auto next=card;
    size_t at=0;
    bool ok=true;
    if(encode)bytes="SD01";
    else if(bytes.size()<4 || bytes.compare(0,4,"SD01")!=0)return false;
    at=4;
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
    auto &d=next.dsp;
    field(d.state,1,DSP_S_HIGHSPEED);
    field(d.last_cmd,1,255);field(d.cmd,1,255);
    field(d.cmd_len,1,DSP_BUFSIZE);field(d.cmd_in_pos,1,DSP_BUFSIZE);
    for(auto &v:d.cmd_in)field(v,1,255);
    for(auto fifo:{&d.in,&d.out}){
        field(fifo->lastval,1,255);
        for(auto &v:fifo->data)field(v,1,255);
        field(fifo->pos,1,DSP_BUFSIZE-1);field(fifo->used,1,DSP_BUFSIZE);
    }
    field(d.test_register,1,255);field(d.write_busy,1,1);
    field(d.highspeed,1,1);field(d.require_irq_ack,1,1);
    field(d.instant_direct_dac,1,1);field(d.force_goldplay,1,1);
    field(d.midi_rwpoll_mode,1,1);field(d.midi_read_interrupt,1,1);
    field(d.midi_read_with_timestamps,1,1);field(d.command_aliases,1,1);
    field(d.dsp_write_busy_time,4,UINT32_MAX);
    field(next.irq.pending_8bit,1,1);field(next.irq.pending_16bit,1,1);
    if(!ok || (!encode && at!=bytes.size()) || d.cmd_in_pos>d.cmd_len)return false;
    // DSP_DoWrite indexes in.data[in.pos] before checking command completion.
    // At an unwound boundary a pending command has parameters remaining;
    // DSP_DoCommand resets cmd/length/input position together on completion.
    if(d.cmd==DSP_NO_COMMAND){if(d.cmd_len || d.in.pos)return false;}
    else if(!d.cmd_len || d.in.pos>=d.cmd_len)return false;
    if(!encode && install){card.dsp=next.dsp;card.irq=next.irq;}
    return true;
}
