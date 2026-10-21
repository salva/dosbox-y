#ifndef DOSBOX_RENDER_PHASE_RECORD_H
#define DOSBOX_RENDER_PHASE_RECORD_H
#include <string>
// No acquired host-buffer capability is claimed here. Acquisition belongs to
// the backend and is never replayed, retired, or serialized by this codec.
template<class State>
bool RENDER_PhaseRecord(std::string &bytes,bool install,bool encode,
    State &state,bool host_updating) {
    if(host_updating)return false;
    if(encode){
        // With no backend acquisition these fields are stale after EndUpdate.
        // They are not consumed before the next StartUpdate resets them; omit
        // them without mutating the live renderer or transporting old addresses.
        std::string out="RU01";
        out.push_back(char(state.updating));out.push_back(char(state.fullFrame));
        out.push_back(char(state.active));out.push_back(char(state.disablerender));
        bytes.swap(out);return true;
    }
    if(bytes.size()!=8 || bytes.compare(0,4,"RU01"))return false;
    for(unsigned i=4;i<8;++i)if(static_cast<unsigned char>(bytes[i])>1)return false;
    if(bool(bytes[6])!=state.active || bool(bytes[7])!=state.disablerender)return false;
    if(install){
        state.updating=bytes[4]!=0;state.fullFrame=bytes[5]!=0;
        // A backend with no active update may retain an obsolete render pointer
        // from the preceding frame. It is not a currently acquired capability.
        state.scale.outWrite=nullptr;state.scale.outPitch=0;
    }
    return true;
}
#endif
