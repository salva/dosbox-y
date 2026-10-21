#ifndef DOSBOX_RENDER_MODE_PREFLIGHT_H
#define DOSBOX_RENDER_MODE_PREFLIGHT_H
#include "render_scaler_identity_record.h"
#include "render_source_rebuild.h"
#include "render_progress_record.h"
#include "render_lines_rebuild.h"
// A detached native description, never a temporary mutation of the live owner.
// Only logical mode preparation runs here: no allocation, backend calls or ticks.
template<class State,class Table>
bool RENDER_SourceModePreflight(std::string &bytes,std::string &mode,
    const State &live,const Table &table,unsigned char *buffer,unsigned size) {
    State staged=live;
    if(!RENDER_ScalerIdentityRecord(mode,true,false,staged,table))return false;
    return RENDER_SourceRebuild(bytes,false,false,staged,buffer,size,
        [](size_t)->void*{return nullptr;},[](void*){});
}
template<class State,class Table>
bool RENDER_ProgressModePreflight(std::string &bytes,std::string &mode,
    const State &live,const Table &table) {
    State staged=live;
    if(!RENDER_ScalerIdentityRecord(mode,true,false,staged,table))return false;
    // The supported simple Normal1x path has no scaler input border.
    return RENDER_ProgressRecord(bytes,false,false,staged.src.height,
        staged.src.height,staged.scale.inLine,staged.scale.outLine);
}
template<class State,class Table>
bool RENDER_LinesModePreflight(std::string &bytes,std::string &mode,
    const State &live,const Table &table) {
    State staged=live;
    if(!RENDER_ScalerIdentityRecord(mode,true,false,staged,table))return false;
    RenderAspectRecipe recipe;uint8_t *rows=nullptr;uint16_t *runs=nullptr;
    unsigned row_count=0,run_count=0;uint64_t index=0;
    return RENDER_LinesRebuild(bytes,false,false,recipe,rows,row_count,runs,
        run_count,index,[](size_t)->void*{return nullptr;},[](void*){},staged.src.height);
}
// Phase has already passed backend-neutral PH03 validation. Join only reads
// bounded logical dimensions/progress, never source-native pitch/acquisition.
template<class State,class Table>
bool RENDER_LinesPhasePreflight(std::string &bytes,std::string &mode,
    std::string &phase,const State &live,const Table &table) {
    if(phase.size()<24 || phase.compare(0,4,"RU09") || phase.compare(8,4,"PH03"))return false;
    auto u32=[&](size_t at){uint32_t n=0;for(unsigned b=0;b<4;++b)n|=uint32_t(uint8_t(phase[at+b]))<<(8*b);return n;};
    const uint64_t width=u32(12),height=u32(16),pixels=u32(20);
    if(!width || !height || pixels>width*height || pixels%width)return false;
    State staged=live;
    if(!RENDER_ScalerIdentityRecord(mode,true,false,staged,table))return false;
    // This joined capability is Normal1x Random: output width is source width.
    if(width!=uint64_t(staged.src.width)*(staged.src.dblw?2u:1u))return false;
    RenderAspectRecipe recipe;uint8_t *rows=nullptr;uint16_t *runs=nullptr;
    unsigned row_count=0,run_count=0;uint64_t index=0;
    return RENDER_LinesRebuild(bytes,false,false,recipe,rows,row_count,runs,
        run_count,index,[](size_t)->void*{return nullptr;},[](void*){},
        staged.src.height,height,pixels/width);
}

#endif
