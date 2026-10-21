// Busy/DMA and recording-service clocks. Shared PIC codec avoids narrowing
// configured long-double recording timestamps to binary64.
static bool SB_ClockLogicalBytes(SB_INFO &card,std::string &bytes,bool install,bool encode)
{
    auto next=card;size_t at=4;
    if(encode)bytes="ST01";
    else if(bytes.size()<4 || bytes.compare(0,4,"ST01"))return false;
    auto real=[&](double &value){
        uint64_t bits=0;
        if(encode){if(!std::isfinite(value))return false;memcpy(&bits,&value,8);
            for(unsigned j=0;j<8;++j)bytes.push_back(char(bits>>(8*j)));}
        else {
            if(at>bytes.size() || bytes.size()-at<8)return false;
            for(unsigned j=0;j<8;++j)bits|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*j);
            memcpy(&value,&bits,8);if(!std::isfinite(value))return false;
        }
        return true;
    };
    if(!real(next.busy_cycle_last_check) || !real(next.busy_cycle_last_poll) ||
       !real(next.last_dma_callback) ||
       !PIC_LogicalClock(bytes,at,next.next_check_record_settings,encode) ||
       (!encode && at!=bytes.size()))return false;
    if(!encode && install){
        card.busy_cycle_last_check=next.busy_cycle_last_check;
        card.busy_cycle_last_poll=next.busy_cycle_last_poll;
        card.last_dma_callback=next.last_dma_callback;
        card.next_check_record_settings=next.next_check_record_settings;
    }
    return true;
}
