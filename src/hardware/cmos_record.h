#ifndef DOSBOX_CMOS_RECORD_H
#define DOSBOX_CMOS_RECORD_H
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>
// RTC calendar/alarm, selected register, IRQ acknowledgement and last update
// instant are logical. PIC owns queued callbacks/deadlines. Rebuild register-B
// decoding and periodic interval locally: never replay I/O or schedule an event.
template<class State,class ClockTime>
bool CMOS_LogicalRecord(std::string &bytes,bool install,bool encode,State &state,
    bool &sync_pending,uint8_t &sync_sec,uint8_t &sync_min,uint8_t &sync_hour) {
    static_assert(sizeof(float)==4 && sizeof(double)==8,"RTC IEEE widths");
    static_assert(std::numeric_limits<double>::is_iec559,"RTC IEEE double");
    static_assert(std::numeric_limits<ClockTime>::is_signed && sizeof(ClockTime)<=8,"RTC signed epoch");
    auto next=state;bool pending=sync_pending;
    uint8_t sec=sync_sec,min=sync_min,hour=sync_hour;
    std::string out="CM02";size_t at=4;bool ok=encode || (bytes.size()==103 && bytes.compare(0,4,"CM02")==0);
    auto byte=[&](auto &v){
        if(encode)out.push_back(char(v));
        else if(at<bytes.size())v=static_cast<typename std::remove_reference<decltype(v)>::type>(uint8_t(bytes[at++]));
        else ok=false;
    };
    auto boolean=[&](bool &v){uint8_t b=v;byte(b);if(b>1)ok=false;v=b!=0;};
    auto word=[&](uint64_t &v){
        if(encode){for(unsigned i=0;i<8;++i)out.push_back(char(v>>(i*8)));}
        else {v=0;for(unsigned i=0;i<8;++i){if(at>=bytes.size()){ok=false;break;}v|=uint64_t(uint8_t(bytes[at++]))<<(i*8);}}
    };
    for(auto &v:next.regs)byte(v);
    boolean(next.nmi);byte(next.reg);byte(next.timer.div);boolean(next.timer.acknowledged);
    byte(next.clock.sec);byte(next.clock.min);byte(next.clock.hour);
    byte(next.clock.weekday);byte(next.clock.day);byte(next.clock.month);
    uint8_t year_low=uint8_t(next.clock.year),year_high=uint8_t(next.clock.year>>8);
    byte(year_low);byte(year_high);next.clock.year=uint16_t(year_low)|(uint16_t(year_high)<<8);
    byte(next.alarm.sec);byte(next.alarm.min);byte(next.alarm.hour);
    int64_t epoch=int64_t(next.clock_time_t);uint64_t epoch_bits=0;
    std::memcpy(&epoch_bits,&epoch,8);word(epoch_bits);std::memcpy(&epoch,&epoch_bits,8);
    uint64_t ended=0;std::memcpy(&ended,&next.last.ended,8);word(ended);std::memcpy(&next.last.ended,&ended,8);
    boolean(pending);byte(sec);byte(min);byte(hour);
    if(!ok || (!encode && at!=bytes.size()) || !std::isfinite(next.last.ended) ||
       epoch<std::numeric_limits<ClockTime>::min() || epoch>std::numeric_limits<ClockTime>::max() ||
       next.timer.div<3 || next.timer.div>15 || next.reg>127 ||
       next.clock.sec>59 || next.clock.min>59 || next.clock.hour>24 ||
       next.clock.weekday<1 || next.clock.weekday>7 || next.clock.day<1 || next.clock.day>31 ||
       next.clock.month<1 || next.clock.month>12 ||
       next.alarm.sec>59 || next.alarm.min>59 || next.alarm.hour>24 ||
       sec>59 || min>59 || hour>23)return false;
    // The emulated 12-hour PM write path accepts 0x8c and retains 24,
    // not normalized zero. Both clock and alarm can therefore reach 24.
    next.clock_time_t=ClockTime(epoch);
    next.bcd=!(next.regs[0xb]&4);next.ampm=!(next.regs[0xb]&2);next.lock=(next.regs[0xb]&0x80)!=0;
    next.timer.delay=1000.0f/(32768.0f/(1<<(next.timer.div-1)));
    if(encode)bytes.swap(out);
    else if(install){state=next;sync_pending=pending;sync_sec=sec;sync_min=min;sync_hour=hour;}
    return true;
}
#endif
