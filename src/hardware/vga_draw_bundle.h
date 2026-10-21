#ifndef DOSBOX_VGA_DRAW_BUNDLE_H
#define DOSBOX_VGA_DRAW_BUNDLE_H
#include "vga_event_state.h"
#include "vga_scan_timing_owner.h"
#include "vga_line_layout.h"
#include "vga_addressing_record.h"
#include "vga_geometry_record.h"
#include "vga_split_record.h"
#include "vga_row_extent.h"
#include "vga_scan_schedule.h"
#include "vga_panning_scale.h"
#include "vga_blank_record.h"
#include "vga_write_visibility_record.h"
#include "vga_font_reconstruction.h"
#include "vga_font_storage.h"
#include "vga_draw_handlers.h"
#include <memory>
#include <vector>
// Demonstrated draw dependencies as one staged owner. Not full VGA configuration
// or host renderer ownership. Native bindings not described here stay destination-owned.
template<class Draw>
bool VGA_DrawBundleRecord(std::string &bytes,bool install,bool encode,Draw &draw,
    uint8_t *memory,size_t memory_size,bool planar,double &fps,double &base,
    int &frames,uint8_t &handler,Draw *decoded=nullptr,const VGA_PlanarFontInputs *fonts=nullptr,VGA_ScanTimingInputs *timing=nullptr,VGA_LineLayoutInputs *layout=nullptr,VGA_EffectiveAddressing *addressing=nullptr,VGA_EffectiveGeometry *geometry=nullptr,VGA_SplitCompareInputs *split=nullptr,VGA_RowExtentInputs *row=nullptr,VGA_ScanSchedule *schedule=nullptr,VGA_PanningSource *panning=nullptr,VGA_BlankInputs *blank=nullptr,const bool *ega_scan=nullptr,VGA_WriteVisibilityInputs *visibility=nullptr) {
    if(visibility && !ega_scan)return false;
    if(ega_scan && !blank)return false;
    if(blank && !panning)return false;
    if(panning && !schedule)return false;
    if(schedule && !row)return false;
    if(row && !split)return false;
    if(split && !geometry)return false;
    if(geometry && !addressing)return false;
    if(addressing && !layout)return false;
    if(layout && !timing)return false;
    if(!memory || (planar && !fonts))return false;
    const bool applied_fonts=planar && visibility;
    if(planar && !applied_fonts){
        uint8_t *resolved[2]={nullptr,nullptr};
        if(!VGA_ReconstructPlanarFonts(resolved,memory,memory_size,
            fonts->mask,fonts->selector,fonts->vga))return false;
        // The live binding may precede a later frame/setup mask change.
        // Until that applied binding history has its own logical owner, never
        // emit a capture whose reconstruction would select different glyphs.
        if(encode && (draw.font_tables[0]!=resolved[0] ||
                      draw.font_tables[1]!=resolved[1]))return false;
    }
    if(encode){
        if(ega_scan && unsigned(draw.mode)!=unsigned(*ega_scan?EGALINE:DRAWLINE))return false;
        if(!VGA_DrawHandlerKnown(handler) || draw.linear_base!=memory)return false;
        std::string event,storage;
        if(!VGA_EventStateRecord(event,false,true,draw,fps,base,frames) ||
           !(planar ? (!applied_fonts || VGA_FontBindingsRecord(storage,false,true,draw.font_tables,memory,memory_size,true)) :
             VGA_FontStorageRecord(storage,false,true,draw.font_tables,memory,
                                 memory_size,draw.font,sizeof(draw.font),false)))return false;
        std::string scan;
        if(timing && !VGA_ScanTimingRecord(scan,false,true,*timing,draw.delay))return false;
        std::string line;
        if(layout && !VGA_LineLayoutRecord(line,false,true,*layout,draw))return false;
        std::string address;
        if(addressing && !VGA_AddressingRecord(address,false,true,*addressing,draw))return false;
        std::string geo;
        if(geometry && !VGA_GeometryRecord(geo,false,true,*geometry,draw))return false;
        std::string split_bytes;
        if(split && !VGA_SplitRecord(split_bytes,false,true,*split,draw))return false;
        std::string row_bytes;
        if(row && !VGA_RowExtentRecord(row_bytes,false,true,*row,draw))return false;
        std::string schedule_bytes;
        if(schedule && !VGA_ScanScheduleRecord(schedule_bytes,false,true,*schedule,draw))return false;
        std::string panning_bytes;
        if(panning && !VGA_PanningScaleRecord(panning_bytes,false,true,*panning,draw))return false;
        std::string blank_bytes;
        if(blank && !VGA_BlankRecord(blank_bytes,false,true,*blank,draw))return false;
        std::string visibility_bytes;
        if(visibility && !VGA_WriteVisibilityRecord(visibility_bytes,false,true,*visibility,draw))return false;
        std::string out=visibility?"VB19":(ega_scan?"VB17":(blank?"VB16":(panning?"VB15":(schedule?"VB14":(row?"VB13":(split?"VB11":(geometry?"VB12":(addressing?"VB08":(layout?"VB07":(timing?"VB06":"VB04"))))))))));out.push_back(char(handler));
        const uint64_t length=event.size();
        for(unsigned i=0;i<8;++i)out.push_back(char(length>>(8*i)));
        out+=event;out+=storage;out+=scan;out+=line;out+=address;out+=geo;out+=split_bytes;out+=row_bytes;out+=schedule_bytes;out+=panning_bytes;out+=blank_bytes;out+=visibility_bytes;
        // Do not expose an effective-input record whose event configuration
        // cannot pass this same reconstruction path on import.
        if(timing && !VGA_DrawBundleRecord(out,false,false,draw,memory,memory_size,
            planar,fps,base,frames,handler,decoded,fonts,timing,layout,addressing,geometry,split,row,schedule,panning,blank,ega_scan,visibility))return false;
        bytes.swap(out);return true;
    }
    if(bytes.size()<13 || bytes.compare(0,4,visibility?"VB19":(ega_scan?"VB17":(blank?"VB16":(panning?"VB15":(schedule?"VB14":(row?"VB13":(split?"VB11":(geometry?"VB12":(addressing?"VB08":(layout?"VB07":(timing?"VB06":"VB04")))))))))))!=0)return false;
    const uint8_t next_handler=static_cast<uint8_t>(bytes[4]);
    if(!VGA_DrawHandlerKnown(next_handler))return false;
    uint64_t length=0;
    for(unsigned i=0;i<8;++i)length|=uint64_t(static_cast<unsigned char>(bytes[5+i]))<<(8*i);
    const size_t visibility_size=visibility?VGA_WriteVisibilityRecordSize:0;
    const size_t blank_size=blank?VGA_BlankRecordSize:0;
    const size_t panning_size=panning?VGA_PanningScaleRecordSize:0;
    const size_t schedule_size=schedule?VGA_ScanScheduleRecordSize:0;
    const size_t row_size=row?VGA_RowExtentRecordSize:0;
    const size_t split_size=split?VGA_SplitRecordSize:0;
    const size_t geo_size=geometry?VGA_GeometryRecordSize:0;
    const size_t address_size=addressing?VGA_AddressingRecordSize:0;
    const size_t line_size=layout?VGA_LineLayoutRecordSize:0;
    const size_t tail=(timing?VGA_ScanTimingRecordSize:0)+line_size+address_size+geo_size+split_size+row_size+schedule_size+panning_size+blank_size+visibility_size; // TS04 exact versioned child size.
    if(bytes.size()-13<tail || length>bytes.size()-13-tail)return false;
    std::string event=bytes.substr(13,size_t(length)),
        storage=bytes.substr(13+size_t(length),bytes.size()-13-size_t(length)-tail);
    std::string scan=timing?bytes.substr(bytes.size()-tail,VGA_ScanTimingRecordSize):std::string();
    std::string line=layout?bytes.substr(bytes.size()-line_size-address_size-geo_size-split_size-row_size-schedule_size-panning_size-blank_size-visibility_size,line_size):std::string();
    std::string address=addressing?bytes.substr(bytes.size()-address_size-geo_size-split_size-row_size-schedule_size-panning_size-blank_size-visibility_size,address_size):std::string();
    std::string geo=geometry?bytes.substr(bytes.size()-geo_size-split_size-row_size-schedule_size-panning_size-blank_size-visibility_size,geo_size):std::string();
    // All allocations and potentially failing child installs target scratch owners.
    std::unique_ptr<Draw> next(new Draw(draw));
    if(ega_scan)next->mode=*ega_scan?EGALINE:DRAWLINE;
    std::string split_bytes=split?bytes.substr(bytes.size()-split_size-row_size-schedule_size-panning_size-blank_size-visibility_size,split_size):std::string();
    std::string row_bytes=row?bytes.substr(bytes.size()-row_size-schedule_size-panning_size-blank_size-visibility_size,row_size):std::string();
    std::string schedule_bytes=schedule?bytes.substr(bytes.size()-schedule_size-panning_size-blank_size-visibility_size,schedule_size):std::string();
    std::string panning_bytes=panning?bytes.substr(bytes.size()-panning_size-blank_size-visibility_size,panning_size):std::string();
    std::string blank_bytes=blank?bytes.substr(bytes.size()-blank_size-visibility_size,blank_size):std::string();
    std::string visibility_bytes=visibility?bytes.substr(bytes.size()-visibility_size):std::string();
    VGA_WriteVisibilityInputs next_visibility;
    if(visibility){next_visibility=*visibility;
        if(!VGA_WriteVisibilityRecord(visibility_bytes,true,false,next_visibility,*next))return false;
    }
    VGA_BlankInputs next_blank;
    if(blank){next_blank=*blank;
        if(!VGA_BlankRecord(blank_bytes,true,false,next_blank,*next))return false;
    }
    VGA_PanningSource next_panning=VGA_PanningSource::Reset;
    if(panning){next_panning=*panning;
        if(!VGA_PanningScaleRecord(panning_bytes,true,false,next_panning,*next))return false;
    }
    VGA_ScanSchedule next_schedule;
    if(schedule){next_schedule=*schedule;
        if(!VGA_ScanScheduleRecord(schedule_bytes,true,false,next_schedule,*next))return false;
    }
    VGA_RowExtentInputs next_row;
    if(row){next_row=*row;
        if(!VGA_RowExtentRecord(row_bytes,true,false,next_row,*next))return false;
    }
    VGA_SplitCompareInputs next_split;
    if(split){next_split=*split;
        if(!VGA_SplitRecord(split_bytes,true,false,next_split,*next))return false;
    }
    VGA_EffectiveGeometry next_geometry;
    if(geometry){next_geometry=*geometry;
        if(!VGA_GeometryRecord(geo,true,false,next_geometry,*next))return false;
    }
    VGA_EffectiveAddressing next_addressing;
    if(addressing){next_addressing=*addressing;
        if(!VGA_AddressingRecord(address,true,false,next_addressing,*next))return false;
    }
    VGA_LineLayoutInputs next_layout;
    if(layout){next_layout=*layout;
        if(!VGA_LineLayoutRecord(line,true,false,next_layout,*next))return false;
    }
    // Setup commits line layout unconditionally, then commits output geometry
    // whenever width/depth differ, without yielding. Resize sentinel draw.width
    // is not authority; compare the two applied logical owners instead.
    if(geometry && layout &&
       (next_layout.width!=uint64_t(next_geometry.width) ||
        next_layout.depth!=uint64_t(next_geometry.depth)))return false;
    VGA_ScanTimingInputs next_timing;
    if(timing){
        next_timing=*timing;
        if(!VGA_ScanTimingRecord(scan,true,false,next_timing,next->delay))return false;
    }
    // Both applied owners commit consecutively in SetupDrawing, without a
    // yield/event boundary. Reject internally contradictory records even when
    // their saved skip happens to match. No destination-state comparison here.
    if(blank){
        if(!next_blank.valid || !next_timing.display_valid)return false;
        const auto clipped=VGA_ResolveBlankGeometry(Bitu(next_blank.display),
            Bitu(next_blank.total),Bitu(next_blank.start),Bitu(next_blank.end),next_blank.enabled);
        if(uint64_t(clipped.display_end)!=next_timing.display_lines)return false;
    }
    if(planar && !applied_fonts){next->planar_mask=fonts->mask;next->linear_mask=(fonts->mask<<2)|3u;}
    // Planar VRAM is installed solely by the backing owner, never by draw.
    std::vector<uint8_t> next_memory;
    if(!planar)next_memory.assign(memory,memory+memory_size);
    double next_fps=fps,next_base=base;int next_frames=frames;
    if(!VGA_EventStateRecord(event,true,false,*next,next_fps,next_base,next_frames) ||
       !(planar ? (applied_fonts ? VGA_FontBindingsRecord(storage,true,false,next->font_tables,memory,memory_size,true) :
           (storage.empty() && VGA_ReconstructPlanarFonts(next->font_tables,memory,memory_size,
             fonts->mask,fonts->selector,fonts->vga))) :
         VGA_FontStorageRecord(storage,true,false,next->font_tables,next_memory.data(),
           memory_size,next->font,sizeof(next->font),false)))return false;
    // VD progress is decoded after GE reconstruction and may carry the
    // width-zero resize sentinel. Any other width must still describe the
    // applied geometry, not silently replace it with a contradictory extent.
    if(geometry && next->width!=0 &&
       uint64_t(next->width)!=uint64_t(next_geometry.width))return false;
    // Rebase scratch-owned font pointers before publishing, without allocating.
    for(unsigned i=0;i<2;++i){
        const size_t offset=planar ? size_t(next->font_tables[i]-memory) :
                                    size_t(next->font_tables[i]-next->font);
        next->font_tables[i]=(planar?memory:draw.font)+offset;
    }
    next->linear_base=memory;
    if(decoded)*decoded=*next;
    if(!install)return true;
    if(!planar)std::memcpy(memory,next_memory.data(),memory_size);
    next->linear_base=memory;
    if(visibility)*visibility=next_visibility;
    if(blank)*blank=next_blank;
    if(panning)*panning=next_panning;
    if(schedule)*schedule=next_schedule;
    if(row)*row=next_row;
    if(split)*split=next_split;
    if(geometry)*geometry=next_geometry;
    if(addressing)*addressing=next_addressing;
    if(layout)*layout=next_layout;
    if(timing)*timing=next_timing;
    draw=*next;fps=next_fps;base=next_base;frames=next_frames;handler=next_handler;
    return true;
}
#endif
