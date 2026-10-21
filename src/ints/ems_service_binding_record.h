#ifndef DOSBOX_EMS_SERVICE_BINDING_RECORD_H
#define DOSBOX_EMS_SERVICE_BINDING_RECORD_H
#include <string>
#include <cstdint>
// ES01's PM interface is a guest callback-segment offset, not a host pointer.
// The constructor sets it from the VCPI PM slot and no guest service changes it.
// Do not compare logical enabled with startup policy: service history is separate.
inline bool EMS_ServiceCallbackJoin(const std::string &service,
                                    const std::string &callbacks,
                                    bool installed,uint32_t callback_size) {
    if(service.size()!=20 || service.compare(0,4,"ES01") ||
       callbacks.size()!=10 || callbacks.compare(0,4,"EC01") ||
       uint8_t(service[6])>1 || uint8_t(service[19])>1)return false;
    const auto number=[](const std::string &s,size_t at,unsigned n){
        uint32_t v=0;for(unsigned i=0;i<n;++i)v|=uint32_t(uint8_t(s[at+i]))<<(8*i);
        return v;
    };
    if(!installed) {
        // An inactive policy has no native callbacks. Other service history is
        // preserved, not normalized or inferred from absent native resources.
        return !number(callbacks,4,2) && !number(callbacks,6,2) && !number(callbacks,8,2);
    }
    const auto pm=number(callbacks,4,2);
    return callback_size && pm && number(callbacks,6,2) && number(callbacks,8,2) &&
        uint64_t(pm)*callback_size==number(service,9,4);
}
#endif
