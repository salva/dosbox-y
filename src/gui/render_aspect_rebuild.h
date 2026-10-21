#ifndef DOSBOX_RENDER_ASPECT_REBUILD_H
#define DOSBOX_RENDER_ASPECT_REBUILD_H
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
// Rebuild local row repetition from the resolved logical presentation recipe.
// Total output height alone is NOT a recipe: fractional carry determines which
// rows repeat. Preserve the production double arithmetic and truncation order.
// No allocations/stores on invalid input; unused destination capacity is local.
inline bool RENDER_AspectRebuild(uint8_t *rows,size_t capacity,uint64_t skip,
    uint64_t height,double scale,uint64_t minimum,uint64_t &output_height) {
    if(!rows || skip>capacity || height>capacity-skip ||
       !std::isfinite(scale) || scale<0 || !minimum)return false;
    // Validate all conversions before publishing any row (or the result).
    auto walk=[&](bool store,uint64_t &total) {
        double carry=0;total=0;
        for(uint64_t y=0;y<height;++y) {
            carry+=scale;uint64_t count=0;
            if(carry>=minimum) {
                // Preserve the legacy truncation to native integer, then
                // uint8 row storage (the returned total precedes narrowing).
                if(!std::isfinite(carry) || carry>=18446744073709551616.0)return false;
                count=uint64_t(carry);carry-=count;
                if(total>std::numeric_limits<uint64_t>::max()-count)return false;
                total+=count;
            }
            if(store)rows[skip+y]=uint8_t(count);
        }
        return true;
    };
    uint64_t total=0;if(!walk(false,total))return false;
    for(uint64_t y=0;y<skip;++y)rows[y]=0;
    walk(true,total);output_height=total;return true;
}
#endif
