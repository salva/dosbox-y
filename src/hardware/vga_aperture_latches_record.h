#ifndef DOSBOX_VGA_APERTURE_LATCHES_RECORD_H
#define DOSBOX_VGA_APERTURE_LATCHES_RECORD_H
#include <string>
// Logical device latches feeding aperture/handler selection. Native page tables,
// resolved BIOS window configuration and backend state are not payload.
static constexpr size_t VGA_ApertureLatchesRecordSize=9;
template<class S3,class Integrated>
bool VGA_ApertureLatchesRecord(std::string &bytes,bool install,bool encode,
                              S3 &s3,Integrated &device,bool &eten,bool &fill) {
    unsigned ext=s3.ext_mem_ctrl,svga=device.svga,force=device.force_A0000;
    unsigned next_eten=eten,next_fill=fill;
    if(!encode){
        if(bytes.size()!=VGA_ApertureLatchesRecordSize || bytes.compare(0,4,"AL02"))return false;
        ext=static_cast<unsigned char>(bytes[4]);
        svga=static_cast<unsigned char>(bytes[5]);force=static_cast<unsigned char>(bytes[6]);
        next_eten=static_cast<unsigned char>(bytes[7]);next_fill=static_cast<unsigned char>(bytes[8]);
        if(svga>1 || force>1 || next_eten>1 || next_fill>1)return false;
    }
    if(encode){std::string out="AL02";out.push_back(char(ext));
        out.push_back(char(svga));out.push_back(char(force));out.push_back(char(next_eten));out.push_back(char(next_fill));bytes.swap(out);
    }else if(install){s3.ext_mem_ctrl=static_cast<uint8_t>(ext);
        device.svga=bool(svga);device.force_A0000=bool(force);eten=bool(next_eten);fill=bool(next_fill);}
    return true;
}
#endif
