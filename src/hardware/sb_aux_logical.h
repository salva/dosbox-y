// Recording-generator and ASP/ESS guest state; not a complete SB file record.
static bool SB_AuxLogicalBytes(SB_INFO &card,std::string &bytes,bool install,bool encode)
{
    auto next=card;size_t at=4;bool ok=true;
    if(encode)bytes="SA01";
    else if(bytes.size()<4 || bytes.compare(0,4,"SA01"))return false;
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
    field(next.recording_source,1,REC_MICROPHONE);field(next.listen_to_recording_source,1,1);
    field(next.gen_input_ofs,4,1);field(next.gen_tone_angle,8,UINT64_MAX);
    for(auto &v:next.gen_hiss_rand)field(v,4,UINT32_MAX);
    uint32_t hiss=encode?uint32_t(next.gen_last_hiss):0;field(hiss,4,UINT32_MAX);
    if(!encode)next.gen_last_hiss=hiss<=INT32_MAX?int32_t(hiss):int32_t(-1-int64_t(UINT32_MAX-hiss));
    field(next.ASP_mode,1,255);
    for(auto &v:next.ASP_regs)field(v,1,255);
    for(auto &v:next.ESSregs)field(v,1,255);
    for(auto &v:next.sb16_8051_mem)field(v,1,255);
    field(next.sb16asp_ram_contents_index,2,2047);
    for(auto &v:next.sb16asp_ram_contents)field(v,1,255);
    field(next.e2.valadd,1,255);field(next.e2.valxor,1,255);
    field(next.pc98_mixctl_reg,1,255);
    if(!ok || (!encode && at!=bytes.size()))return false;
    if(!encode && install){
        // Install only fields carried here; preserve destination bindings and
        // all sibling logical records. No callbacks or host input are invoked.
        card.recording_source=next.recording_source;
        card.listen_to_recording_source=next.listen_to_recording_source;
        card.gen_input_ofs=next.gen_input_ofs;card.gen_tone_angle=next.gen_tone_angle;
        memcpy(card.gen_hiss_rand,next.gen_hiss_rand,sizeof(card.gen_hiss_rand));
        card.gen_last_hiss=next.gen_last_hiss;card.ASP_mode=next.ASP_mode;
        memcpy(card.ASP_regs,next.ASP_regs,sizeof(card.ASP_regs));
        memcpy(card.ESSregs,next.ESSregs,sizeof(card.ESSregs));
        memcpy(card.sb16_8051_mem,next.sb16_8051_mem,sizeof(card.sb16_8051_mem));
        card.sb16asp_ram_contents_index=next.sb16asp_ram_contents_index;
        memcpy(card.sb16asp_ram_contents,next.sb16asp_ram_contents,sizeof(card.sb16asp_ram_contents));
        card.e2=next.e2;card.pc98_mixctl_reg=next.pc98_mixctl_reg;
    }
    return true;
}
