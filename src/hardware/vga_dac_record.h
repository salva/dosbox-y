#ifndef DOSBOX_VGA_DAC_RECORD_H
#define DOSBOX_VGA_DAC_RECORD_H
#include <cstdint>
#include <string>
constexpr size_t VGA_DacRecordSize=4+6+8+16+768+512+1024+2+3+4;
// Preserve consumed palette lookup tables and partial guest DAC write state.
// No palette I/O replay: it could render or mutate unrelated host state.
template<class Dac>
bool VGA_DacRecord(std::string &bytes,bool install,bool encode,Dac &dac,
                   unsigned char (&partial)[3],unsigned &deferred) {
    Dac staged=dac;unsigned char next_partial[3]{};unsigned next_deferred=deferred;
    size_t at=4;bool valid=true;
    std::string out;if(encode)out="DP01";
    else if(bytes.size()!=VGA_DacRecordSize || bytes.compare(0,4,"DP01"))return false;
    auto integer=[&](uint64_t value,unsigned width)->uint64_t {
        if(encode){for(unsigned b=0;b<width;++b)out.push_back(char(value>>(8*b)));return value;}
        uint64_t result=0;for(unsigned b=0;b<width;++b)result|=uint64_t(static_cast<unsigned char>(bytes[at++]))<<(8*b);
        return result;
    };
    auto byte=[&](uint8_t &value){value=uint8_t(integer(value,1));};
    byte(staged.bits);byte(staged.pel_mask);byte(staged.pel_index);
    byte(staged.state);byte(staged.write_index);byte(staged.read_index);
    const uint64_t first=integer(staged.first_changed,8);
    if(first>256)valid=false;else staged.first_changed=decltype(staged.first_changed)(first);
    for(auto &value:staged.combine)byte(value);
    for(auto &rgb:staged.rgb){byte(rgb.red);byte(rgb.green);byte(rgb.blue);}
    for(auto &value:staged.xlat16)value=uint16_t(integer(value,2));
    for(auto &value:staged.xlat32)value=uint32_t(integer(value,4));
    byte(staged.hidac_counter);byte(staged.reg02);
    for(unsigned i=0;i<3;++i)next_partial[i]=uint8_t(integer(partial[i],1));
    next_deferred=unsigned(integer(deferred,4));
    // Native index/state domains; RGB bytes and lookup values are transported
    // verbatim, not recomputed under destination renderer configuration.
    if((staged.bits!=6 && staged.bits!=8) || staged.pel_index>2 || staged.state>1)valid=false;
    if(!valid)return false;
    if(encode){bytes.swap(out);return true;}
    if(install){dac=staged;for(unsigned i=0;i<3;++i)partial[i]=next_partial[i];deferred=next_deferred;}
    return true;
}
#endif
