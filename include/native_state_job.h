/* GPL-2.0-or-later. Native frozen-state job resources, independent of Lua.
 * Archive objects borrow descriptors; projections must not close them first.
 */
#ifndef DOSBOX_NATIVE_STATE_JOB_H
#define DOSBOX_NATIVE_STATE_JOB_H
#include "dosbox.h"
#include "native_control_owner.h"
#include <memory>
#include <string>

namespace NativeState {
struct Job {
    uint64_t id=0, start=0, deadline=0, end=0;
    NativeControl::Lease lease;
    int fd=-1, directory=-1;
    bool load=false,mutated=false,loaded=false,poisoned=false;
    uint64_t generation=0;
    bool save=false, temporary=false, published=false, durable=false;
    bool cleanup_attempted=false, cleanup_failed=false, archive_valid=false;
    uint64_t archive_bytes=0;
    char archive_sha256[65]={};
    std::string staging,name,cleanup_path;
    SaveState::FileManifestIdentity identity;
    std::unique_ptr<SaveState::ArchiveSave> writer;
    bool pending=false, cancel_requested=false;
    std::string handle,path;
    const char *code="", *run="";
    bool usable_E=false;
    std::unique_ptr<SaveState::ArchiveRead> cursor;

    // Once-only settlement retains immutable terminal facts for connected
    // owners. Frontend session projections do not govern native cleanup.
    void settle(const char *reason, uint64_t now, uint64_t authority_generation,
                const char *run_state, bool usable_authority);
    // After attachment evaluators/resource users unwind. Failed cleanup keeps
    // evidence and prevents silent reuse; ordinary terminal slots are released.
    bool retire();
};
}
#endif
