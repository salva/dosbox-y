#ifndef DOSBOX_INT10_MODE_TABLES_RECORD_H
#define DOSBOX_INT10_MODE_TABLES_RECORD_H
#include "int10_mode_record.h"
#include <vector>
#include <functional>
struct INT10_ModeTable {VideoModeBlock *entries;size_t count;bool terminated=false;};
// BT01 schema fixes table order and sizes. No native pointer or generated ROM
// bytes. Selected-table relationship is a logical ordinal; UINT32_MAX denotes
// an independently owned selected descriptor and zero denotes absent selection.
inline bool INT10_ModeTablesRecord(std::string &bytes,bool install,bool encode,
    const INT10_ModeTable *tables,size_t count,VideoModeBlock *&selected,std::function<bool()> *prepared=nullptr) {
    size_t total=0;for(size_t t=0;t<count;++t){
        if(tables[t].count>UINT32_MAX-total)return false;
        total+=tables[t].count;
    }
    if(total>=UINT32_MAX)return false;
    uint32_t binding=selected?UINT32_MAX:0;
    std::string out="BT01";size_t at=8;
    std::vector<VideoModeBlock> staged;
    if(!encode){
        if(total>(SIZE_MAX-8)/INT10_ModeRecordSize ||
           bytes.size()!=8+total*INT10_ModeRecordSize || bytes.compare(0,4,"BT01"))return false;
        binding=0;for(unsigned b=0;b<4;++b)binding|=uint32_t(static_cast<unsigned char>(bytes[4+b]))<<(8*b);
        if(binding!=UINT32_MAX && binding>total)return false;
        staged.reserve(total);
    }
    size_t ordinal=0;
    for(size_t t=0;t<count;++t)for(size_t i=0;i<tables[t].count;++i){
        auto next=tables[t].entries[i];bool present=true;std::string record;
        if(encode){
            if(selected==&tables[t].entries[i])binding=uint32_t(ordinal+1);
            if(!INT10_ModeRecord(record,false,true,next,present))return false;
            out+=record;
        }else{
            record=bytes.substr(at,INT10_ModeRecordSize);at+=INT10_ModeRecordSize;
            if(!INT10_ModeRecord(record,true,false,next,present) || !present)return false;
            staged.push_back(next);
        }
        ++ordinal;
        // Native lookup walks until mode ffff, not a bounded count. The fixed
        // terminal slot is structural, unlike editable ordinary descriptors.
        if(tables[t].terminated && i+1==tables[t].count && next.mode!=0xffff)return false;
    }
    if(encode){for(unsigned b=0;b<4;++b)out.insert(out.begin()+4+b,char(binding>>(8*b)));bytes.swap(out);return true;}
    if(prepared){
        std::vector<INT10_ModeTable> bindings(tables,tables+count);
        *prepared=[bindings,staged,binding,&selected](){
            size_t ordinal=0;
            for(const auto &table:bindings)for(size_t i=0;i<table.count;++i){
                table.entries[i]=staged[ordinal];
                if(binding==ordinal+1)selected=&table.entries[i];
                ++ordinal;
            }
            if(!binding)selected=nullptr;
            return true;
        };return true;
    }
    if(!install)return true;
    // All allocation, decoding and validation complete before the first store.
    ordinal=0;
    for(size_t t=0;t<count;++t)for(size_t i=0;i<tables[t].count;++i){
        tables[t].entries[i]=staged[ordinal];
        if(binding==ordinal+1)selected=&tables[t].entries[i];
        ++ordinal;
    }
    if(!binding)selected=nullptr;
    return true;
}
#endif
