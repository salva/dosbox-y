#ifndef DOSBOX_EMS_HANDLE_RECORD_H
#define DOSBOX_EMS_HANDLE_RECORD_H
#include <string>
#include <vector>
#include <cstdint>
#include "xms_handle_record.h"
// EH01 retains all handle fields, including stale saved-map/name history.
// Mapping validity belongs to the mapping/routing owner join: stale saved maps
// can name subsequently freed handles and must not be normalized or rejected.
template<class Handle,class Allocation>
bool EMS_HandleRecord(std::string &bytes,bool capture,bool apply,Handle *live,
                      unsigned count,const Allocation &allocation) {
    if(!live || count!=200)return false;
    const auto put=[](std::string &out,uint32_t v,unsigned n){
        for(unsigned i=0;i<n;++i)out.push_back(char(v>>(8*i)));
    };
    if(capture) {
        std::string out="EH01";put(out,count,2);
        for(unsigned i=0;i<count;++i) {
            const auto &h=live[i];put(out,h.pages,2);put(out,uint32_t(h.mem),4);
            out.append(h.name,8);out.push_back(h.saved_page_map?1:0);
            for(const auto &m:h.page_map){put(out,m.handle,2);put(out,m.page,2);}
        }
        if(!EMS_HandleRecord(out,false,false,live,count,allocation))return false;
        bytes.swap(out);return true;
    }
    constexpr size_t stride=31;
    if(bytes.size()!=6+size_t(count)*stride || bytes.compare(0,4,"EH01"))return false;
    const auto get=[&](size_t at,unsigned n){uint32_t v=0;
        for(unsigned i=0;i<n;++i)v|=uint32_t(static_cast<unsigned char>(bytes[at+i]))<<(8*i);
        return v;};
    if(get(4,2)!=count)return false;
    // Decode everything before changing any live handle. Saved Memory graph
    // certifies exact chain heads; unique heads then exclude same-owner overlap
    // because MAL1 itself rejects merged chains.
    std::vector<Handle> next(count);
    for(unsigned i=0;i<count;++i) {
        size_t at=6+size_t(i)*stride;auto &h=next[i];
        h.pages=uint16_t(get(at,2));at+=2;
        const auto raw=get(at,4);at+=4;
        if(raw>uint32_t(INT32_MAX) && raw!=UINT32_MAX)return false;
        h.mem=raw==UINT32_MAX?-1:int32_t(raw);
        for(unsigned j=0;j<8;++j)h.name[j]=bytes[at++];
        const auto saved=get(at++,1);if(saved>1)return false;
        h.saved_page_map=saved!=0;
        for(auto &m:h.page_map){m.handle=uint16_t(get(at,2));at+=2;m.page=uint16_t(get(at,2));at+=2;}
        if(h.pages==0xffff) {
            if(h.mem!=0)return false; // startup/free resets it; retains other history
        } else if(!h.pages) {
            if(h.mem!=0 && h.mem!=-1)return false; // allocated-zero or resized-zero
        } else {
            if(!allocation.MatchesAllocationPages(h.mem,uint64_t(h.pages)*4u))return false;
            for(unsigned j=0;j<i;++j)if(next[j].pages && next[j].pages!=0xffff && next[j].mem==h.mem)return false;
        }
    }
    if(apply)for(unsigned i=0;i<count;++i)live[i]=next[i];
    return true;
}
// EL01 is the EMS-owned handle + bookkeeping-map join. CPU paging owns live
// first-MB translations (PM01); do not reconstruct those by replaying EMS APIs.
// Both current bookkeeping and saved maps may refer to freed/reallocated handles.
template<class Handle,class Mapping,class Allocation>
bool EMS_LogicalRecord(std::string &bytes,bool capture,bool apply,Handle *live,
                       unsigned count,Mapping *frame,Mapping *segments,
                       const Allocation &allocation) {
    if(!live || !frame || !segments || count!=200)return false;
    constexpr size_t handles_length=6206;
    constexpr size_t length=4+handles_length+(4+64)*4;
    if(!capture && (bytes.size()!=length || bytes.compare(0,4,"EL01")))return false;
    // Staging is detached and all children are checked before live effects.
    Handle staged[200]={};
    for(unsigned i=0;i<count;++i)staged[i]=live[i];
    std::string handles=capture?std::string():bytes.substr(4,handles_length);
    if(!EMS_HandleRecord(handles,capture,!capture,staged,count,allocation))return false;
    Mapping next_frame[4]={},next_segments[64]={};
    if(capture) {
        std::string out="EL01";out+=handles;
        for(unsigned i=0;i<68;++i) {
            const auto &m=i<4?frame[i]:segments[i-4];
            for(unsigned j=0;j<2;++j)out.push_back(char(m.handle>>(8*j)));
            for(unsigned j=0;j<2;++j)out.push_back(char(m.page>>(8*j)));
        }
        bytes.swap(out);return true;
    }
    size_t at=4+handles_length;
    const auto word=[&](){uint16_t v=static_cast<unsigned char>(bytes[at++]);
        v|=uint16_t(static_cast<unsigned char>(bytes[at++]))<<8;return v;};
    for(unsigned i=0;i<68;++i) {
        auto &m=i<4?next_frame[i]:next_segments[i-4];
        m.handle=word();m.page=word();
    }
    if(apply) {
        for(unsigned i=0;i<count;++i)live[i]=staged[i];
        for(unsigned i=0;i<4;++i)frame[i]=next_frame[i];
        for(unsigned i=0;i<64;++i)segments[i]=next_segments[i];
    }
    return true;
}
// Completed-capture join, never destination live ledgers. MAL1 guarantees
// unmerged chains, so two admitted nonempty allocations overlap iff heads match.
template<class Allocation>
bool EMS_XMSAllocationJoin(const std::string &logical,const std::string &xms,
                           const Allocation &allocation) {
    struct Mapping {uint16_t handle,page;};
    struct Handle {uint16_t pages;int32_t mem;char name[8];bool saved_page_map;Mapping page_map[4];};
    Handle handles[200]={};Mapping frame[4]={},segments[64]={};
    std::string ems=logical;
    if(!EMS_LogicalRecord(ems,false,true,handles,200,frame,segments,allocation))return false;
    if(xms=="XN01")return true;
    if(xms.size()<8 || xms.compare(0,4,"XH01"))return false;
    uint32_t count=0;for(unsigned i=0;i<4;++i)count|=uint32_t(uint8_t(xms[4+i]))<<(8*i);
    if(count<4 || count>256)return false;
    struct Block {uint64_t size;int32_t mem;uint8_t locked;bool free;};
    Block blocks[256]={};std::string saved=xms;
    if(!XMS_HandleRecord(saved,true,false,blocks,count,[&](int32_t head,uint64_t kb){
        return allocation.MatchesContiguousAllocation(head,kb);
    }))return false;
    for(unsigned i=1;i<count;++i)if(!blocks[i].free && blocks[i].size)
        for(const auto &h:handles)if(h.pages && h.pages!=0xffff && h.mem==blocks[i].mem)return false;
    return true;
}
#endif
