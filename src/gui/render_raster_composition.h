#ifndef DOSBOX_RENDER_RASTER_COMPOSITION_H
#define DOSBOX_RENDER_RASTER_COMPOSITION_H
#include <string>
#include <cstdint>
// Common renderer continuation join. Preflight is detached against saved mode
// and presentation phase; individual owners rebuild their native allocations.
// Caller owns fatal disposal if an allocation/install fails after mutation.
template<class Source,class Lines,class Progress,class SourceCheck,class LinesCheck,class ProgressCheck>
bool RENDER_RasterComposition(std::string &bytes,bool install,bool encode,
    std::string &mode,std::string &phase,Source source,Lines lines,Progress progress,
    SourceCheck source_check,LinesCheck lines_check,ProgressCheck progress_check) {
    std::string records[3];
    if(encode){
        if(!source(records[0],false,true) || !lines(records[1],false,true) ||
           !progress(records[2],false,true))return false;
    }else{
        if(bytes.size()<28 || bytes.compare(0,4,"RR01"))return false;
        size_t at=28;
        for(unsigned n=0;n<3;++n){
            uint64_t length=0;
            for(unsigned b=0;b<8;++b)length|=uint64_t(uint8_t(bytes[4+n*8+b]))<<(8*b);
            if(length>bytes.size()-at)return false;
            records[n]=bytes.substr(at,size_t(length));at+=size_t(length);
        }
        if(at!=bytes.size())return false;
    }
    if(!source_check(records[0],mode) || !lines_check(records[1],mode,phase) ||
       !progress_check(records[2],mode))return false;
    if(encode){
        std::string out="RR01";
        for(auto &record:records)for(unsigned b=0;b<8;++b)out.push_back(char(uint64_t(record.size())>>(8*b)));
        for(auto &record:records)out+=record;
        bytes.swap(out);return true;
    }
    if(!install)return true;
    return source(records[0],true,false) && lines(records[1],true,false) && progress(records[2],true,false);
}
#endif
