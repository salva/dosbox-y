// Disney-owned scalar/FIFO continuation. Channel and lifecycle remain destination
// owned; enclosing Mixer must coordinate their records and PIC events separately.
static bool DISNEY_LogicalBytes(std::string &bytes,bool install,bool encode) {
    if(!disney.chan || !disney.mo)return false;
    auto next=disney;size_t at=0;bool ok=true;
    auto integer=[&](uint64_t &v,unsigned width){
        if(encode)for(unsigned j=0;j<width;++j)bytes.push_back(char(v>>(8*j)));
        else {if(at+width>bytes.size()){ok=false;return;}v=0;
            for(unsigned j=0;j<width;++j)v|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);at+=width;}
    };
    auto field=[&](auto &value,unsigned width,uint64_t max){
        uint64_t v=encode?uint64_t(value):0;integer(v,width);if(v>max)ok=false;
        if(!encode)value=static_cast<typename std::remove_reference<decltype(value)>::type>(v);
    };
    auto clock=[&](double &value){
        static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,"Disney binary64");
        uint64_t v=0;if(encode)memcpy(&v,&value,8);integer(v,8);
        if(!encode)memcpy(&value,&v,8);if(!std::isfinite(value)||value<0)ok=false;
    };
    if(encode)bytes="DI01";
    else {if(bytes.size()<4||bytes.compare(0,4,"DI01"))return false;at=4;}
    field(next.data,1,255);field(next.status,1,255);field(next.control,1,255);
    for(auto &dac:next.da){
        for(auto &v:dac.buffer)field(v,1,255);
        field(dac.used,2,DISNEY_SIZE);clock(dac.speedcheck_sum);clock(dac.speedcheck_last);
        field(dac.speedcheck_failed,1,1);field(dac.speedcheck_init,1,1);field(dac.last_dac,1,255);
    }
    field(next.last_used,8,std::numeric_limits<Bitu>::max());field(next.stereo,1,1);
    uint8_t leader=255;
    if(encode){
        if(disney.leader==&disney.da[0])leader=0;
        else if(disney.leader==&disney.da[1])leader=1;
        else if(disney.leader)return false;
    }
    field(leader,1,255);if(leader!=255 && leader>1)ok=false;
    field(next.state,1,DS_ANALYZING);
    field(next.interface_det,8,std::numeric_limits<Bitu>::max());
    field(next.interface_det_ext,8,std::numeric_limits<Bitu>::max());
    if(!ok||(!encode&&at!=bytes.size()))return false;
    if(!encode&&install){
        // Rebind interior pointer to destination storage, never stack staging.
        next.leader=leader==255?nullptr:&disney.da[leader];
        disney=next;
    }
    return true;
}
