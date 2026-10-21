#include <limits>
#include <cmath>
#include <string>
// Shared native PIC-clock record; preserves configured binary precision.
static bool PIC_LogicalClock(std::string &bytes,size_t &at,pic_tickindex_t &value,bool encode) {
    bool ok=true;
    auto integer=[&](uint64_t &v,unsigned width){
        if(encode)for(unsigned j=0;j<width;++j)bytes.push_back(char(v>>(8*j)));
        else {if(at+width>bytes.size()){ok=false;return;}v=0;
            for(unsigned j=0;j<width;++j)v|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);at+=width;}
    };
        constexpr int digits=std::numeric_limits<pic_tickindex_t>::digits;
        static_assert(std::numeric_limits<pic_tickindex_t>::radix==2 && digits<=64,"PIC binary clock");
        uint64_t significand=0,exponent=0,negative=0;
        if(encode) {
            if(!std::isfinite(value)){return false;}
            negative=value<0;
            if(value!=0){int e=0;auto fraction=std::frexp(std::fabs(value),&e);
                if(e<=-32768||e>32767){return false;}
                significand=uint64_t(std::ldexp(fraction,digits));exponent=uint64_t(e+32768);}
        }
        integer(significand,8);integer(exponent,2);integer(negative,1);
        if(negative>1 || (!significand && negative))ok=false;
        if(!encode) {
            if(!significand){if(exponent)ok=false;value=0;}
            else {
                if(!(significand&(uint64_t(1)<<(digits-1)))||!exponent)ok=false;
                value=std::ldexp(pic_tickindex_t(significand),int(exponent)-32768-digits);
                if(value==0||!std::isfinite(value))ok=false;
                else {int e=0;auto fraction=std::frexp(value,&e);
                    if(uint64_t(std::ldexp(fraction,digits))!=significand||e!=int(exponent)-32768)ok=false;}
            }
        }
    if(!encode && negative)value=-value;
    return ok;
}
