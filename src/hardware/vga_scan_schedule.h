#ifndef DOSBOX_VGA_SCAN_SCHEDULE_H
#define DOSBOX_VGA_SCAN_SCHEDULE_H
#include "dosbox.h"
#include <string>
// Logical applied raster schedule, not the scaler which selected it. Source0
// is initial zero state;1 counts/renders all lines;2 counts every line but emits
// alternate lines. This decision affects guest raster progress and split timing.
struct VGA_ScanSchedule {uint8_t source=0;};
template<class Draw>
void VGA_ApplyScanSchedule(VGA_ScanSchedule &effective,Draw &draw,VGA_ScanSchedule next){
    draw.render_max=next.source==0?0:(next.source==1?1:2);
    draw.doublescan_effect=next.source==1;effective=next;
}
static constexpr size_t VGA_ScanScheduleRecordSize=8;
template<class Draw>
bool VGA_ScanScheduleRecord(std::string &bytes,bool install,bool encode,
                           VGA_ScanSchedule &effective,Draw &draw){
    auto next=effective;
    if(!encode){
        if(bytes.size()!=8 || bytes.compare(0,4,"SC01") || bytes[5] || bytes[6] || bytes[7])return false;
        next.source=uint8_t(bytes[4]);
    }
    if(next.source>2)return false;
    if(encode){
        if(draw.render_max!=(next.source==0?0:(next.source==1?1:2)) ||
           bool(draw.doublescan_effect)!=(next.source==1))return false;
        std::string out="SC01";out.push_back(char(next.source));out.append(3,0);bytes.swap(out);
    }else if(install)VGA_ApplyScanSchedule(effective,draw,next);
    return true;
}
#endif
