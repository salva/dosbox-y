#ifndef DOSBOX_VGA_LINE_LAYOUT_H
#define DOSBOX_VGA_LINE_LAYOUT_H
#include <cstdint>
#include <limits>
#include <string>
// Effective output layout at the line-length commit, not draw.width: override
// handling can clear that field as a resize sentinel without changing stride.
struct VGA_LineLayoutInputs {
    uint64_t width=0,depth=0;
    bool valid=false;
};
template<class Draw,class Count>
void VGA_ApplyLineLayout(VGA_LineLayoutInputs &effective,Draw &draw,Count width,Count bpp) {
    draw.line_length=width*((bpp+1)/8);
    effective.width=uint64_t(width);effective.depth=uint64_t(bpp);effective.valid=true;
}
static constexpr size_t VGA_LineLayoutRecordSize=20;
template<class Draw>
bool VGA_LineLayoutRecord(std::string &bytes,bool install,bool encode,
    VGA_LineLayoutInputs &effective,Draw &draw) {
    auto next=effective;
    if(!encode){
        if(bytes.size()!=VGA_LineLayoutRecordSize || bytes.compare(0,4,"LY01"))return false;
        uint64_t fields[2]{};
        for(unsigned f=0;f<2;++f)for(unsigned b=0;b<8;++b)
            fields[f]|=uint64_t(uint8_t(bytes[4+8*f+b]))<<(8*b);
        next.width=fields[0];next.depth=fields[1];next.valid=true;
    }
    // Native output modes use these depths. This is local codec admission, not
    // permission to exclude other enabled devices from whole-profile acceptance.
    if(!next.valid || (next.depth!=8 && next.depth!=15 && next.depth!=16 &&
       next.depth!=24 && next.depth!=32))return false;
    const uint64_t pixel_bytes=(next.depth+1)/8;
    if(next.width>uint64_t(std::numeric_limits<decltype(draw.line_length)>::max())/pixel_bytes)return false;
    if(encode){
        std::string out="LY01";
        for(auto n:{next.width,next.depth})for(unsigned b=0;b<8;++b)out.push_back(char(n>>(8*b)));
        bytes.swap(out);return true;
    }
    if(install){draw.line_length=decltype(draw.line_length)(next.width*pixel_bytes);effective=next;}
    return true;
}
#endif
