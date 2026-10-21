#ifndef DOSBOX_RENDER_ASPECT_OWNER_H
#define DOSBOX_RENDER_ASPECT_OWNER_H
#include "render_aspect_rebuild.h"
// Resolved presentation description, not row-cache contents or allocation shape.
// It is retained at mode construction; not yet an archive schema/admission claim.
struct RenderAspectRecipe {
    uint64_t skip=0,height=0,minimum=0;
    double scale=0;
    bool valid=false;
};
template<class Allocate,class Release>
bool RENDER_AspectPrepare(const RenderAspectRecipe &recipe,uint8_t *&rows,
    unsigned &capacity,uint64_t &output,Allocate allocate,Release release) {
    if(!recipe.valid || !recipe.height || recipe.height>8192 || recipe.skip>16)return false;
    const unsigned required=unsigned(recipe.skip+recipe.height+16);
    // Build detached, including guards. Invalid recipe or allocation failure
    // leaves both the live table and its capacity/result untouched.
    auto *next=static_cast<uint8_t*>(allocate(required));
    if(!next)return false;
    for(unsigned i=0;i<required;++i)next[i]=8;
    uint64_t total=0;
    if(!RENDER_AspectRebuild(next,required,recipe.skip,recipe.height,
        recipe.scale,recipe.minimum,total)){release(next);return false;}
    auto *old=rows;rows=next;capacity=required;output=total;release(old);return true;
}
#endif
