#ifndef DOSBOX_RENDER_LINES_REBUILD_H
#define DOSBOX_RENDER_LINES_REBUILD_H
#include "render_aspect_owner.h"
#include <cstring>
#include <string>
#include <functional>
#include <memory>
#include <cstdlib>
// Recipe replaces aspect allocation bytes. Only the active changed-run prefix
// is retained: it describes already-emitted presentation, not unused capacity.
// Backend changed-line publication still consumes this prefix at EndUpdate.
template<class Index,class Allocate,class Release>
bool RENDER_LinesRebuild(std::string &bytes,bool install,bool encode,
    RenderAspectRecipe &recipe,uint8_t *&aspect,unsigned &aspect_count,
    uint16_t *&changed,unsigned &changed_count,Index &index,
    Allocate allocate,Release release,uint64_t expected_height=0,uint64_t expected_output=UINT64_MAX,
    uint64_t expected_emitted=UINT64_MAX) {
    RenderAspectRecipe next=recipe;uint64_t last=index;size_t at=4;
    std::string out;
    if(encode)out="RL02";
    else if(bytes.size()<44 || bytes.compare(0,4,"RL02"))return false;
    auto integer=[&](uint64_t n,unsigned width){
        if(encode){for(unsigned b=0;b<width;++b)out.push_back(char(n>>(8*b)));return n;}
        uint64_t result=0;for(unsigned b=0;b<width;++b)result|=uint64_t(uint8_t(bytes[at++]))<<(8*b);return result;
    };
    next.skip=integer(next.skip,8);next.height=integer(next.height,8);
    next.minimum=integer(next.minimum,8);
    uint64_t bits=0;static_assert(sizeof(double)==8,"recipe binary64");
    std::memcpy(&bits,&next.scale,8);bits=integer(bits,8);std::memcpy(&next.scale,&bits,8);
    last=integer(last,8);next.valid=true;
    if(!next.height || next.height>8192 || next.skip>16 ||
       (expected_height && next.height!=expected_height) ||
       last>next.height+next.skip || (encode && (!recipe.valid || !changed || last>=changed_count)) ||
       (!encode && bytes.size()!=44+2*(last+1)))return false;
    // Fixed bounded scratch validates arithmetic and captured derived rows
    // without an allocation or live mutation during preflight.
    uint8_t rebuilt[8224];uint64_t total=0;
    if(!RENDER_AspectRebuild(rebuilt,sizeof rebuilt,next.skip,next.height,
        next.scale,next.minimum,total))return false;
    // Runs describe emitted rows, not arbitrary uint16 values. Validate before
    // any allocation or live store; install re-reads this validated prefix.
    const size_t runs_at=at;uint64_t emitted=0;
    for(uint64_t i=0;i<=last;++i){
        const uint64_t count=encode?changed[i]:integer(0,2);
        if(count>total-emitted)return false;
        emitted+=count;
    }
    if((expected_output!=UINT64_MAX && total!=expected_output) ||
       (expected_emitted!=UINT64_MAX && emitted!=expected_emitted))return false;
    at=runs_at;
    if(encode){
        if(!aspect || aspect_count<next.skip+next.height ||
           std::memcmp(aspect,rebuilt,size_t(next.skip+next.height)))return false;
        for(uint64_t i=0;i<=last;++i)integer(changed[i],2);
        bytes.swap(out);return true;
    }
    if(!install)return true;
    const unsigned capacity=unsigned(next.skip+next.height+16);
    auto *rows=static_cast<uint8_t*>(allocate(capacity));
    if(!rows)return false;
    auto *runs=static_cast<uint16_t*>(allocate(capacity*sizeof(uint16_t)));
    if(!runs){release(rows);return false;}
    for(unsigned i=0;i<capacity;++i){rows[i]=8;runs[i]=(i&1)?0:8192;}
    std::memcpy(rows,rebuilt,size_t(next.skip+next.height));
    for(uint64_t i=0;i<=last;++i)runs[i]=uint16_t(integer(0,2));
    auto *old_aspect=aspect;auto *old_changed=changed;
    aspect=rows;changed=runs;aspect_count=changed_count=capacity;
    index=Index(last);recipe=next;release(old_aspect);release(old_changed);return true;
}

template<class Index>
bool RENDER_PrepareLinesRebuild(const std::string &bytes,RenderAspectRecipe &recipe,
    uint8_t *&aspect,unsigned &aspect_count,uint16_t *&changed,unsigned &changed_count,
    Index &index,std::function<bool()> &prepared) {
    struct Storage {uint8_t *rows=nullptr;uint16_t *runs=nullptr;
        ~Storage(){free(rows);free(runs);}};
    auto owned=std::make_shared<Storage>();auto next=recipe;auto last=index;
    unsigned rows=0,runs=0;auto copy=bytes;
    if(!RENDER_LinesRebuild(copy,true,false,next,owned->rows,rows,owned->runs,runs,last,
        [](size_t n){return malloc(n);},[](void *p){free(p);}))return false;
    auto *old_rows=aspect;auto *old_runs=changed;
    const auto old_row_count=aspect_count,old_run_count=changed_count;
    prepared=[=,&recipe,&aspect,&aspect_count,&changed,&changed_count,&index](){
        if(!owned->rows || !owned->runs || aspect!=old_rows || changed!=old_runs ||
           aspect_count!=old_row_count || changed_count!=old_run_count)return false;
        free(aspect);free(changed);aspect=owned->rows;changed=owned->runs;
        owned->rows=nullptr;owned->runs=nullptr;aspect_count=rows;changed_count=runs;
        recipe=next;index=last;return true;
    };return true;
}
#endif
