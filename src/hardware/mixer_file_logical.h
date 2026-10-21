// Strict file composition; codecs own native preflight and installation.
// Qualification remains separate: a schema is not an installed-runtime claim.
static bool MIXER_FileLogicalBytes(std::string &bytes,bool install,bool encode,const char **rejection=nullptr)
{
    const char *reasons[]={"mixer_global_capture_preflight_failed","mixer_opl_capture_preflight_failed",
        "mixer_mpu_capture_preflight_failed","mixer_speaker_capture_preflight_failed","mixer_sb_capture_preflight_failed"};
    const char *import_reasons[]={"mixer_global_import_preflight_failed","mixer_opl_import_preflight_failed",
        "mixer_mpu_import_preflight_failed","mixer_speaker_import_preflight_failed","mixer_sb_import_preflight_failed"};
    if(rejection)*rejection=nullptr;
    using Codec=bool (*)(std::string &,bool,bool);
    const Codec codecs[]={MIXER_GlobalLogicalBytes,OPL_FileRecord,
        MPU401_FileRecord,PCSPEAKER_ChannelLogicalBytes,SB_FileRecord};
    std::string output="MF01";std::string parts[5];size_t at=4;
    if(!encode && (bytes.size()<4 || bytes.compare(0,4,"MF01")))return false;
    for(unsigned i=0;i<5;++i){
        if(encode){
            if(!codecs[i](parts[i],false,true) || parts[i].size()>UINT32_MAX){
                if(rejection)*rejection=reasons[i];return false;}
            const uint32_t size=uint32_t(parts[i].size());
            for(unsigned j=0;j<4;++j)output.push_back(char(size>>(8*j)));
            output+=parts[i];
        }else{
            if(at>bytes.size() || bytes.size()-at<4)return false;
            uint32_t size=0;
            for(unsigned j=0;j<4;++j)size|=uint32_t(static_cast<unsigned char>(bytes[at++]))<<(8*j);
            if(size>bytes.size()-at)return false;
            parts[i]=bytes.substr(at,size);at+=size;
            if(!codecs[i](parts[i],false,false)){
                if(rejection)*rejection=import_reasons[i];return false;}
        }
    }
    if(!encode && at!=bytes.size())return false;
    if(encode)bytes.swap(output);
    else if(install){
        // All owners preflight before the first mutation. A failed install is
        // still false (potential partial effects); callers must dispose, not
        // report effect:none or attempt rollback/replay.
        for(unsigned i=0;i<5;++i)if(!codecs[i](parts[i],true,false))return false;
    }
    return true;
}

// Transitional preparation at the composition owner: global ring is fully typed;
// device children retain their existing validated codecs until owning stages land.
static std::unique_ptr<SaveState::FileInstallStage> MIXER_PrepareFileInstall(const std::string &bytes) {
    auto checked=bytes;if(!MIXER_FileLogicalBytes(checked,false,false))return {};
    struct Stage final : SaveState::FileInstallStage {
        std::function<bool()> global,mpu,speaker,opl,sb;
        bool used=false;
        bool commit() noexcept override {
            if(used)return false;used=true;
            try {
                if(!global())return false;
                for(unsigned i=0;i<4;++i){
                    if(i==0){if(!opl())return false;}
                    else if(i==1){if(!mpu())return false;}
                    else if(i==2){if(!speaker())return false;}
                    else if(!sb())return false;
                }
                return true;
            }catch(...){return false;}
        }
    };
    auto stage=std::unique_ptr<Stage>(new Stage);size_t at=4;
    for(unsigned i=0;i<5;++i){
        uint32_t length=0;for(unsigned j=0;j<4;++j)length|=uint32_t(uint8_t(bytes[at++]))<<(8*j);
        auto part=bytes.substr(at,length);at+=length;
        if(i==0){if(!MIXER_PrepareGlobalLogicalBytes(part,false,false,&stage->global))return {};}
        else if(i==1){if(!OPL_PrepareFileRecord(part,stage->opl))return {};}
        else if(i==2){if(!MPU401_PrepareFileRecord(part,stage->mpu))return {};}
        else if(i==3){if(!PCSPEAKER_PrepareChannelLogicalBytes(part,stage->speaker))return {};}
        else if(!SB_PrepareFileRecord(part,stage->sb))return {};
    }
    return std::unique_ptr<SaveState::FileInstallStage>(stage.release());
}
