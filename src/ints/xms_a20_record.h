#ifndef DOSBOX_XMS_A20_RECORD_H
#define DOSBOX_XMS_A20_RECORD_H
#include <string>
#include <cstdint>
#include <climits>
// Logical XMS bookkeeping only. Physical A20 is installed by the memory owner;
// do not replay XMS_EnableA20/port writes during restore. No relationship between
// global/count/physical is imposed: DOS helpers and direct guest port writes can
// change them independently. The joined machine preflight owns cross-owner rules.
inline bool XMS_A20Record(std::string &bytes,bool install,bool encode,
                          bool &global,int &local) {
    if(encode) {
        if(local<0)return false;
        std::string out="XA01";out.push_back(global?1:0);
        const uint32_t value=uint32_t(local);
        for(unsigned i=0;i<4;++i)out.push_back(char(value>>(8*i)));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=9 || bytes.compare(0,4,"XA01") || uint8_t(bytes[4])>1)return false;
    uint32_t value=0;
    for(unsigned i=0;i<4;++i)value|=uint32_t(uint8_t(bytes[5+i]))<<(8*i);
    if(value>uint32_t(INT_MAX))return false;
    if(install){global=bytes[4]!=0;local=int(value);}
    return true;
}
#endif
