// Strict MM01 field codec, deliberately independent of native struct layout.
// Callback allocations stay destination-owned; guest far addresses are logical.
#include <type_traits>
#include <cstring>
#include <cmath>
#include "../hardware/pic_logical_clock.h"
namespace MouseLogical {
struct Stream {
    std::string &bytes;size_t at=0;bool encode,ok=true;
    void integer(uint64_t &value,unsigned width) {
        if(encode)for(unsigned i=0;i<width;++i)bytes.push_back(char(value>>(8*i)));
        else {
            if(at>bytes.size() || width>bytes.size()-at){ok=false;return;}
            value=0;for(unsigned i=0;i<width;++i)value|=uint64_t(uint8_t(bytes[at++]))<<(8*i);
        }
    }
    template<class T> typename std::enable_if<std::is_integral<T>::value>::type scalar(T &value) {
        uint64_t bits=encode?uint64_t(value):0;integer(bits,sizeof(T));
        if(!encode){
            if(std::is_same<T,bool>::value && bits>1){ok=false;return;}
            // Copy unsigned representation: no out-of-range signed conversion.
            using U=typename std::make_unsigned<typename std::conditional<std::is_same<T,bool>::value,uint8_t,T>::type>::type;
            U raw=U(bits);if(std::is_same<T,bool>::value)value=bool(raw);
            else std::memcpy(&value,&raw,sizeof(T));
        }
    }
    void scalar(double &value) {
        static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,"MM01 IEEE binary64");
        uint64_t bits=0;if(encode)std::memcpy(&bits,&value,8);
        scalar(bits);if(!encode)std::memcpy(&value,&bits,8);
        if(!std::isfinite(value))ok=false;
    }
    void scalar(float &value) {
        static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,"MM01 IEEE binary32");
        uint32_t bits=0;if(encode)std::memcpy(&bits,&value,4);
        scalar(bits);if(!encode)std::memcpy(&value,&bits,4);
        if(!std::isfinite(value))ok=false;
    }
};
template<class State> bool fields(std::string &bytes,State &state,bool encode) {
    Stream io{bytes,0,encode};auto scalar=[&](auto &v){io.scalar(v);};size_t &at=io.at;
#include "mouse_logical_fields.inc"
    return io.ok && (encode || at==bytes.size());
}
}
