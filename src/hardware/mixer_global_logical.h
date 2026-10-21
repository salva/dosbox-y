#include <functional>
#include <memory>
// Included by mixer.cpp after its guest-time globals. Host SDL queues and nested
// device state are separate owners; this record alone cannot qualify a capture.
static bool MIXER_PrepareGlobalLogicalBytes(std::string &bytes, bool install, bool encode,
                                     std::function<bool()> *prepared)
{
    auto next = mixer;
    auto counter = mixer_sample_counter;
    auto epoch = mixer_start_pic_time;
    size_t at = 0;
    bool ok = true;
    auto integer = [&](uint64_t &v, unsigned width) {
        if (encode) {
            for (unsigned j=0;j<width;++j) bytes.push_back(char(v>>(8*j)));
        } else {
            if (at+width>bytes.size()) { ok=false; return; }
            v=0;
            for (unsigned j=0;j<width;++j)
                v|=uint64_t(static_cast<unsigned char>(bytes[at+j]))<<(8*j);
            at+=width;
        }
    };
    auto field = [&](auto &value, unsigned width, uint64_t maximum) {
        uint64_t v=encode?uint64_t(value):0;
        integer(v,width);
        if (v>maximum) ok=false;
        if (!encode) value=static_cast<typename std::remove_reference<decltype(value)>::type>(v);
    };
    auto signed32 = [&](int32_t &value) {
        uint64_t v=encode?uint32_t(value):0; integer(v,4);
        if (!encode) value=v<=INT32_MAX?int32_t(v):int32_t(-1-int64_t(UINT32_MAX-v));
    };
    auto real32 = [&](float &value) {
        static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,"mixer binary32");
        uint32_t bits=0; if (encode) memcpy(&bits,&value,4);
        uint64_t v=bits; integer(v,4);
        if (!encode) { bits=uint32_t(v); memcpy(&value,&bits,4); }
        if (!std::isfinite(value)) ok=false;
    };
    if (encode) bytes="MG01";
    else {
        if (bytes.size()<4 || bytes.compare(0,4,"MG01")) return false;
        at=4;
    }
    // Configuration equality: restoring continuation must not silently change
    // host output/profile settings. Mutable prebuffer phase is encoded below.
    field(next.freq,4,UINT32_MAX); field(next.blocksize,4,UINT32_MAX);
    field(next.work_wrap,4,MIXER_BUFSIZE);
    for (auto &v:next.mastervol) real32(v);
    for (auto &v:next.recordvol) real32(v);
    field(next.nosound,1,1); field(next.swapstereo,1,1);
    field(next.sampleaccurate,1,1); field(next.dc_bias_adj,1,1);
    field(next.mute,1,1); field(next.prebuffer_samples,4,MIXER_BUFSIZE);
    if (!next.freq || !next.blocksize || !next.work_wrap ||
        next.blocksize>=next.work_wrap || next.freq!=mixer.freq ||
        next.blocksize!=mixer.blocksize || next.work_wrap!=mixer.work_wrap ||
        next.nosound!=mixer.nosound || next.swapstereo!=mixer.swapstereo ||
        next.sampleaccurate!=mixer.sampleaccurate || next.dc_bias_adj!=mixer.dc_bias_adj ||
        next.mute!=mixer.mute || next.prebuffer_samples!=mixer.prebuffer_samples)
        return false;
    for (unsigned j=0;j<2;++j)
        if (next.mastervol[j]!=mixer.mastervol[j] || next.recordvol[j]!=mixer.recordvol[j]) return false;
    field(next.work_in,4,MIXER_BUFSIZE-1); field(next.work_out,4,MIXER_BUFSIZE-1);
    field(next.pos,4,MIXER_BUFSIZE); field(next.done,4,MIXER_BUFSIZE);
    field(next.prebuffer_wait,1,1);
    for (auto &row:next.work) for (auto &v:row) signed32(v);
    for (auto &v:next.last_dac) signed32(v);
    for (auto &v:next.dc_adj) signed32(v);
    for (auto phase:{&next.samples_per_ms,&next.samples_this_ms,&next.samples_rendered_ms}) {
        field(phase->w,4,UINT32_MAX); field(phase->fn,4,UINT32_MAX); field(phase->fd,4,UINT32_MAX);
    }
    // samples_rendered_ms.fd is assigned the *remainder* by MIXER_MixData,
    // unlike the divisor fields in the other two fractions. Zero is valid.
    if (!next.samples_per_ms.fd || !next.samples_this_ms.fd ||
        next.samples_per_ms.fn>=next.samples_per_ms.fd ||
        next.samples_this_ms.fn>=next.samples_this_ms.fd ||
        next.samples_this_ms.w>MIXER_BUFSIZE ||
        next.samples_rendered_ms.w>next.samples_this_ms.w ||
        next.samples_rendered_ms.fd>=next.samples_this_ms.fd ||
        next.work_in>=next.work_wrap || next.work_out>=next.work_wrap ||
        next.work_in+next.samples_this_ms.w>MIXER_BUFSIZE) return false;
    uint64_t n=counter; integer(n,8); counter=n;
    static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,"mixer binary64");
    uint64_t bits=0; if (encode) memcpy(&bits,&epoch,8);
    integer(bits,8); if (!encode) memcpy(&epoch,&bits,8);
    if (!std::isfinite(epoch) || epoch<0 || !ok || (!encode && at!=bytes.size())) return false;
    // Destination list ownership never comes from the record. No audio API,
    // render, callback, channel reset or allocation after the first assignment.
    if (!encode && (install || prepared)) {
        // Allocate the large accumulation ring on the preparation side, never
        // while another owner has already installed. Native list isn't payload.
        auto state=std::make_shared<decltype(next)>(next);
        auto commit=[state,counter,epoch](){
            const auto &n=*state;
            if(mixer.channels!=n.channels || mixer.freq!=n.freq ||
               mixer.blocksize!=n.blocksize || mixer.work_wrap!=n.work_wrap ||
               mixer.nosound!=n.nosound || mixer.swapstereo!=n.swapstereo ||
               mixer.sampleaccurate!=n.sampleaccurate || mixer.dc_bias_adj!=n.dc_bias_adj ||
               mixer.mute!=n.mute || mixer.prebuffer_samples!=n.prebuffer_samples)return false;
            for(unsigned i=0;i<2;++i)if(mixer.mastervol[i]!=n.mastervol[i] ||
                mixer.recordvol[i]!=n.recordvol[i])return false;
            mixer=n;mixer_sample_counter=counter;mixer_start_pic_time=epoch;
            return true;
        };
        if(prepared)*prepared=std::move(commit);else return commit();
    }
    return true;
}

static bool MIXER_GlobalLogicalBytes(std::string &bytes,bool install,bool encode) {
    return MIXER_PrepareGlobalLogicalBytes(bytes,install,encode,nullptr);
}
