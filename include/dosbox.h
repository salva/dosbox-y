/*
 *  Copyright (C) 2002-2021  The DOSBox Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */


#ifndef DOSBOX_DOSBOX_H
#define DOSBOX_DOSBOX_H

#if !defined (WIN32)
/* for mkdir_p, needed by emscripten */
#include <sys/stat.h>
#endif
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <vector>

#include "clockdomain.h"
#include "config.h"

/* HACK: To make SDL3 porting easier, define SDL2 to prevent SDL1 code from compiling */
#if defined(C_SDL3) && !defined(C_SDL2)
# define C_SDL2 1
#endif

/* allow for OS-free builds where the MS-DOS emulation is disabled and
 * you have to provide your own boot disks to run MS-DOS or whatever you like. */
#ifdef C_OSFREE
# define OSFREE 1
#endif

#if defined(OS2) && defined(C_SDL2)
#undef VERSION
#endif

#if defined(C_HAVE_LINUX_KVM) && (C_TARGETCPU == X86 || C_TARGETCPU == X86_64)
# define C_HAVE_LINUX_KVM_X86
#endif

#if defined(C_ICONV)
/* good */
#elif defined(C_ICONV_WIN32)
/* good */
#else
/* auto-pick */
 #if defined(_WIN32) || defined(WINDOWS)
  #define C_ICONV_WIN32 1 /* use the Win32 API */
 #else
  #pragma warning "iconv backend not chosen, will become mandatory at some point"
 #endif
#endif

/* Mac OS X: There seems to be a problem with Macbooks where the touchpad
             is seen by SDL2 as a "touchscreen", even though the screen is
	     not a touchscreen. The result is DOSBox-X getting mixed messages
             from both the mouse cursor and the touch pad, which makes the
             interface unusable. The solution is to ignore touch events on
             Mac OS X.

             Perhaps if DOSBox-X is someday ported to run on an iPad (with
             a touchscreen) this can be made conditional to allow touch
             events there. */
#if defined(C_SDL2) && defined(MACOSX)
# define IGNORE_TOUCHSCREEN
#endif

/* SANITY CHECK */
#if defined(C_HEAVY_DEBUG) && !defined(C_DEBUG)
# error If C_HEAVY_DEBUG is defined, then so must C_DEBUG
#endif
/* ------------ */

#if defined(_MSC_VER)
# include <sys/types.h>
# include <sys/stat.h>

/* Microsoft has their own stat/stat64 scheme */
# define pref_stat			_stati64
# define pref_struct_stat	struct _stat64
#else
/* As long as FILE_OFFSET_BITS==64 Linux is quite good at allowing stat to work with 64-bit sizes */
# define pref_stat			stat
# define pref_struct_stat	struct stat
#endif

// TODO: The autoconf script should test the size of long double
#if defined(_MSC_VER)
// Microsoft C++ sizeof(long double) == sizeof(double)
#elif defined(__arm__) || defined(__aarch64__)
// ARMv7 (Raspberry Pi) does not have long double, sizeof(long double) == sizeof(double)
// ARM 64 has a quadruple-precision float instead of the 80-bit extended precision one used by x87
#else
// GCC, other compilers, have sizeof(long double) == 10 80-bit IEEE
#define HAS_LONG_DOUBLE		1
#endif

GCC_ATTRIBUTE(noreturn) void		E_Exit(const char * format,...) GCC_ATTRIBUTE( __format__(__printf__, 1, 2));

typedef Bits cpu_cycles_count_t;
typedef Bitu cpu_cycles_countu_t;

class Config;
class Section;

#if defined(__GNUC__)
# define DEPRECATED __attribute__((deprecated))
#else
# define DEPRECATED
#endif

enum MachineType {
	MCH_HERC,
	MCH_CGA,
	MCH_TANDY,
	MCH_PCJR,
	MCH_EGA,
	MCH_VGA,
	MCH_AMSTRAD,
	MCH_PC98,

    MCH_FM_TOWNS,                    // STUB!!

    MCH_MCGA,                        // IBM PS/2 model 30 Multi-Color Graphics Adapter
    MCH_MDA,

    MCH_OLIVETTI,                    // Olivetti M24 / AT&T 6300 "OGC": CGA superset + 640x400 mono (mode 0x40)
    MCH_3270PC                       // IBM 3270 PC (5271): CGA superset + APA modes 0x30 (720x350 mono) / 0x31 (360x350 4-color)
};

enum HerculesCard {
	HERC_GraphicsCard,
	HERC_GraphicsCardPlus,
	HERC_InColor
};

enum SVGACards {
	SVGA_None,
	SVGA_S3Trio,
	SVGA_TsengET4K,
	SVGA_TsengET3K,
	SVGA_ParadisePVGA1A,
	SVGA_ATI,
	SVGA_DOSBoxIG                // special "integrated graphics" emulator accelerated card
};

enum S3Card {
    S3_Generic,                      // Generic emulation, minimal set
    S3_86C928,                       // 86C928 [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%2086C928%20GUI%20Accelerator%20%281992%2d09%29%2epdf]
    S3_Vision864,                    // Vision864 [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20Vision864%20Graphics%20Accelerator%20%281994%2d10%29%2epdf]
    S3_Vision868,                    // Vision868 [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20Vision868%20Multimedia%20Accelerator%20%281995%2d04%29%2epdf]
    S3_Vision964,                    // Vision964 [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20Vision964%20Graphics%20Accelerator%20%281995%2d01%29%2epdf]
    S3_Vision968,                    // Vision968 [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20Vision968%20Multimedia%20Accelerator%20%281995%2d04%29%2epdf]
    S3_Trio32,                       // Trio32 [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20Trio32%e2%88%95Trio64%20Integrated%20Graphics%20Accelerators%20%281995%2d03%29%2epdf]
    S3_Trio64,                       // Trio64 [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20Trio32%e2%88%95Trio64%20Integrated%20Graphics%20Accelerators%20%281995%2d03%29%2epdf]
    S3_Trio64V,                      // Trio64V+ [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20Trio64V%2b%20Integrated%20Graphics%20and%20Video%20Accelerator%20%281995%2d07%29%2epdf]

    // all cards beyond this point have S3D acceleration

    S3_ViRGE,                        // ViRGE [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20ViRGE%20Integrated%203D%20Accelerator%20%281996%2d08%29%2epdf]
    S3_ViRGEVX                       // ViRGE VX [http://hackipedia.org/browse.cgi/Computer/Platform/PC%2c%20IBM%20compatible/Video/VGA/SVGA/S3%20Graphics%2c%20Ltd/S3%20ViRGE%E2%88%95VX%20Integrated%203D%20Accelerator%20(1996-06).pdf]
};

enum ATICard {
	ATI_EGAVGAWonder,            // ATI 18800 EGA/VGA Wonder
	ATI_VGAWonder,               // ATI 28800-1 VGA Wonder
	ATI_VGAWonderPlus,           // ATI 28800-2 VGA Wonder+
	ATI_VGAWonderXL,             // ATI 28800-4 VGA WonderXL
	ATI_VGAWonderXL24,           // ATI 28800-6 VGA Wonder
	ATI_Mach8,                   // ATI 38800-1
	ATI_Mach32,                  // ATI 68800-3
	ATI_Mach64                   // ATI 88800GX
};

typedef Bitu				(LoopHandler)(void);

extern Config*				control;
extern SVGACards			svgaCard;
extern ATICard				atiCard;
extern S3Card				s3Card;
extern HerculesCard			hercCard;
extern MachineType			machine;
extern bool             SDLNetInited, uselfn;
extern bool				mono_cga;
extern bool				DEPRECATED mainline_compatible_mapping;
extern bool				DEPRECATED mainline_compatible_bios_mapping;

#ifdef __SSE__
extern bool				sse2_available;
extern bool				avx2_available;
#endif

void                    MSG_Add(const char*,const char*);      // Add messages to the internal languagefile
const char*             MSG_Get(char const *);                 // Get messages from the internal languagefile
std::string             formatString(const char* format, ...); // Generates a formatted string using a format specifier and variable arguments.

namespace MachineService { enum class Kind; }
#if C_DEBUG_LUA
void Debugger_LeanStartup();
#endif
void DOSBOX_RunMachine(); // unclassified by default
// Consume a decoder callback at the normal machine boundary, preserving
// callback identity and nonrecursive page-fault policy for every caller.
Bitu DOSBOX_DispatchCallback(Bits callback);
Bits DOSBOX_DispatchDecoder();
void DOSBOX_RunMachine(MachineService::Kind kind);
void					DOSBOX_SetLoop(LoopHandler * handler);
void					DOSBOX_SetNormalLoop();

void MenuBrowseImageFile(char drive, bool arc, bool boot, bool multiple, const std::string &dev_spec=std::string(), const std::string &dev_spec_opts=std::string());

/* machine tests for use with if() statements */
#define IS_TANDY_ARCH			((machine==MCH_TANDY) || (machine==MCH_PCJR))
#define IS_EGAVGA_ARCH			((machine==MCH_EGA) || (machine==MCH_VGA))
#define IS_JEGA_ARCH            (machine==MCH_EGA && jp_ega)
#define IS_EGA_ARCH             (machine==MCH_EGA)
#define IS_VGA_ARCH             (machine==MCH_VGA)
#define IS_PC98_ARCH            (machine==MCH_PC98)

#define IS_FM_TOWNS             (machine==MCH_FM_TOWNS)

/* machine tests for use with switch() statements */
#define TANDY_ARCH_CASE			MCH_TANDY: case MCH_PCJR
#define EGAVGA_ARCH_CASE		MCH_EGA: case MCH_VGA
#define VGA_ARCH_CASE			MCH_VGA
#define PC98_ARCH_CASE			MCH_PC98

#define FM_TOWNS_ARCH_CASE      MCH_FM_TOWNS

extern ClockDomain			clockdom_PCI_BCLK;
extern ClockDomain			clockdom_ISA_OSC;
extern ClockDomain			clockdom_ISA_BCLK;

signed long long time_to_clockdom(ClockDomain &src,double t);
unsigned long long update_clockdom_from_now(ClockDomain &dst);

extern bool enable_pc98_jump;

#ifndef UNICODE_BOM
#define UNICODE_BOM 0xFEFF
#endif

typedef char utf8_t;
typedef uint16_t utf16_t;

/* for DOS filename handling we want a toupper that uses the MS-DOS code page within not the locale of the host */
int ascii_toupper(int c);

enum {
    BOOTHAX_NONE=0,
    BOOTHAX_MSDOS
};

extern uint32_t guest_msdos_LoL;
extern uint16_t guest_msdos_mcb_chain;
extern uint32_t guest_msdos_dev_chain;
extern int boothax;

/* C++11 user-defined literal, to help with byte units */
typedef unsigned long long bytecount_t;

static inline constexpr bytecount_t operator""_bytes(const bytecount_t x) {
    return x;
}

static inline constexpr bytecount_t operator""_parabytes(const bytecount_t x) { /* AKA bytes per segment increment in real mode */
    return x << bytecount_t(4u);
}

static inline constexpr bytecount_t operator""_kibibytes(const bytecount_t x) {
    return x << bytecount_t(10u);
}

static inline constexpr bytecount_t operator""_pagebytes(const bytecount_t x) { /* bytes per 4KB page in protected mode */
    return x << bytecount_t(12u);
}

static inline constexpr bytecount_t operator""_mibibytes(const bytecount_t x) {
    return x << bytecount_t(20u);
}

static inline constexpr bytecount_t operator""_gibibytes(const bytecount_t x) {
    return x << bytecount_t(30u);
}

static inline constexpr bytecount_t operator""_tebibytes(const bytecount_t x) {
    return x << bytecount_t(40u);
}

/* and the same, for variables */

static inline constexpr bytecount_t _bytes(const bytecount_t x) {
    return x;
}

static inline constexpr bytecount_t _parabytes(const bytecount_t x) { /* AKA bytes per segment increment in real mode */
    return x << bytecount_t(4u);
}

static inline constexpr bytecount_t _kibibytes(const bytecount_t x) {
    return x << bytecount_t(10u);
}

static inline constexpr bytecount_t _pagebytes(const bytecount_t x) { /* bytes per 4KB page in protected mode */
    return x << bytecount_t(12u);
}

static inline constexpr bytecount_t _mibibytes(const bytecount_t x) {
    return x << bytecount_t(20u);
}

static inline constexpr bytecount_t _gibibytes(const bytecount_t x) {
    return x << bytecount_t(30u);
}

static inline constexpr bytecount_t _tebibytes(const bytecount_t x) {
    return x << bytecount_t(40u);
}

enum {
	PREVCAP_NONE=0,
	PREVCAP_BLANK,
	PREVCAP_INVISIBLE
};

extern unsigned int preventcap;

bool CheckPreventCap(void);
void ApplyPreventCap(void);
void ApplyPreventCapMenu(void);

#endif /* DOSBOX_DOSBOX_H */

#ifndef SAVE_STATE_H_INCLUDED
#define SAVE_STATE_H_INCLUDED

#define WRITE_POD(x,y) \
	stream.write(reinterpret_cast<const char*>( (x) ), sizeof( (y) ) );

#define WRITE_POD_SIZE(x,y) \
	stream.write(reinterpret_cast<const char*>( (x) ), (y) );

#define READ_POD(x,y) \
	stream.read(reinterpret_cast<char*>( (x) ), sizeof( (y) ) );

#define READ_POD_SIZE(x,y) \
	stream.read(reinterpret_cast<char*>( (x) ), (y) );



class SaveState
{
public:
    static SaveState& instance();

   typedef std::string Error;
    static const size_t MAX_PAGE = 10, SLOT_COUNT = 10; //slot: [0,...,SLOT_COUNT - 1]

    void save   (size_t slot);       //throw (Error)
    void load   (size_t slot) const; //throw (Error)
    // Process-local, bounded snapshots of the existing registered components.
    // Trusted internal bytes only: no archive/path/flagged-file restore.
    typedef std::map<std::string, std::string> Checkpoint;
    // DYLS component array only (count + sorted name/schema/length/CRC32).
    // Input must be completed strict capture bytes with exact owner schemas.
    // Does not qualify components or construct profile/drive/program metadata.
    static bool fileComponentRecords(const Checkpoint &parts,
                                    const std::map<std::string,uint32_t> &schemas,
                                    std::string &out);
    // Resolve strict schema identities at the registered payload owners, never
    // infer them from registry names or legacy serializer success.
    bool registeredFileComponentRecords(const Checkpoint &parts, std::string &out) const;
    struct FileManifestFile { std::string path, sha256; uint64_t size=0; };
    struct FileManifestDrive {
        uint8_t letter=0;
        std::string host_path;
        std::vector<FileManifestFile> files;
    };
    // Inventory actual plain host files under a canonical absolute directory.
    // stop must report cancellation/deadline; checked throughout traversal/read.
    // Mount read-only admission and later revalidation remain the live owner's job.
    static bool captureFileManifestDrive(uint8_t letter, const std::string &path,
                                        const std::function<bool()> &stop,
                                        FileManifestDrive &out);
    static bool validateFileManifestDrive(const FileManifestDrive &expected,
                                         const std::function<bool()> &stop);
    // DYLS v2 / machine-description schema 1. Representation is not native
    // profile admission: callers must resolve and qualify the actual machine.
    struct FileMachineValue {
        std::string name;
        enum class Type : uint8_t { boolean=1, unsigned_integer=2, text=3 };
        Type type=Type::text;
        uint64_t number=0;
        std::string text;
    };
    struct FileMachineOwner {
        std::string instance, model;
        uint32_t model_schema=0;
        bool hardware=false;
        std::vector<FileMachineValue> configuration;
    };
    struct FileMachineResource {
        std::string owner, kind; // port, memory, irq, dma; half-open ranges
        uint64_t start=0, length=0;
    };
    struct FileMachineBinding {
        std::string owner, record, path, installer;
        uint32_t schema=0; // top-level schema; nested path uses model schema
    };
    struct FileMachineDescription {
        uint32_t schema=0;
        std::string profile;
        std::vector<FileMachineOwner> owners;
        // Directed topology edges: source instance, connection name, target.
        struct Link { std::string source, connection, target; };
        std::vector<Link> links;
        std::vector<FileMachineResource> resources;
        std::vector<FileMachineBinding> bindings;
    };
    struct FileManifestIdentity {
        FileMachineDescription machine;
        std::string build_sha256; // raw32, not hexadecimal
        uint8_t pointer_width=0, endian=0;
        std::vector<FileManifestDrive> drives;
        std::string program, program_sha256; // drive-qualified path/raw32
    };
    // Resolve a successful-open receipt against completed drive inventory.
    // Output changes only on a unique exact match; never guess basename/alias.
    static bool resolveFileManifestProgram(const std::string &program,
        const std::vector<FileManifestDrive> &drives, std::string &sha256);
    // Bootstrap external namespace subset: plain ASCII 8.3, no generated aliases.
    // Inventory provenance/actual read-only mounts remain the caller's gate.
    static bool bootstrapFileDependencies(const FileManifestIdentity &identity);
    // Explicit DYLS v2 encoding, not runtime/profile validation. Missing machine
    // description rejects; never infer a machine from a profile/build label.
    // Caller qualifies actual configuration and immutable drive inventories.
    bool fileManifest(const FileManifestIdentity &identity, const Checkpoint &parts,
                      std::string &out) const;
    // Source-side admission: supplied description must match freshly composed
    // native owners before payload validation/publication. Dependencies must
    // already be pinned by the caller; this does not grant profile readiness.
    bool resolvedFileManifest(const FileManifestIdentity &identity,
                              const Checkpoint &parts, std::string &out) const;
    // Canonical bounded semantic preflight against a caller-pinned destination
    // dependency/release identity and freshly composed actual native owners.
    // Does not scan/admit mounts, qualify a profile, install, or grant readiness.
    // Unknown/missing/extra records refuse before payload validation callbacks.
    bool preflightFileManifest(const std::string &manifest,
                              const FileManifestIdentity &resolved,
                              const Checkpoint &parts) const;
    // Strict selected-profile transaction. All semantic preflight precedes the
    // mutation boundary; check is exact-frame/lease/deadline authority, sampled
    // before and between effects. false is permitted ONLY before mutation.
    // Once mutation begins any refusal/exception throws FileInstallFatal; caller
    // MUST dispose the guest before returning to suspended EXEC/callback stacks.
    struct FileInstallFatal {};
    bool installFileManifest(const std::string &manifest,
                             const FileManifestIdentity &resolved,
                             const Checkpoint &parts,
                             const std::function<bool()> &check);
    // Compose the actual enabled registry; output remains unchanged if any
    // native owner cannot describe its hardware/logical children and bindings.
    // Explicit selected-profile composition. Bootstrap is a distinct fresh
    // machine, never an alias for lean1; selection does not grant readiness.
    static bool fileMachineProfileKnown(const std::string &profile);
    // Closed bootstrap model catalogue only; actual supplements/structural
    // composition and payload/dependency qualification remain separate gates.
    static bool bootstrapFileMachineCatalogue(const FileMachineDescription &machine);
    bool describeFileMachine(FileMachineDescription &out,
        const std::string &profile="exec-real-ro.lean1",
        std::string *rejected_component=nullptr) const;

    bool checkpointSave(Checkpoint &parts, size_t limit);
    bool checkpointLoad(const Checkpoint &parts);
    // Emulator-thread staging primitive for the strict file job owner. Admission,
    // exclusive lease, deadlines and publication remain the caller's duties.
    class Capture {
    public:
        enum class Result { pending, complete, failed };
        Capture(const Capture &) = delete;
        Capture &operator=(const Capture &) = delete;
        Capture(Capture &&other);
        Capture &operator=(Capture &&) = delete;
        bool qualificationCurrent() const; // completed strict bytes retain original owner schemas
        Result step(); // at most one existing registered component per call
        const Checkpoint &parts() const { return bytes; }
    private:
        friend class SaveState;
        Capture(SaveState &owner, size_t limit, bool file_payload);
        SaveState &owner;
        size_t limit, total = 0, index = 0;
        bool file_payload;
        std::vector<std::string> names;
        std::map<std::string,uint32_t> schemas; // bound at first strict step, not admission
        Checkpoint bytes;
        Result state = Result::pending;
    };
    Capture beginCapture(size_t limit, bool file_payload = false) { return Capture(*this, limit, file_payload); }
    // Write a private staging ZIP to an already exclusively created regular FD.
    // No paths, publication, manifest admission or guest mutation here. Caller
    // retains FD ownership and must dispose failed output; unsupported off POSIX.
    // Borrows immutable captured bytes and FD until destruction. Construction
    // validates only; each step writes at most one entry (or closes the ZIP).
    class ArchiveWrite {
    public:
        using Result = Capture::Result;
        ArchiveWrite(int fd, const Checkpoint &parts,
                     const std::string &manifest, size_t file_limit,
                     const std::string &manifest_entry = "manifest.json");
        ~ArchiveWrite();
        ArchiveWrite(const ArchiveWrite &) = delete;
        ArchiveWrite &operator=(const ArchiveWrite &) = delete;
        Result step();
    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    static bool writeCaptureArchive(int fd, const Checkpoint &parts,
                                    const std::string &manifest, size_t file_limit);
    // Native preflight cursor: at most one ZIP entry per step, caller-held FD.
    class ArchiveRead {
    public:
        using Result = Capture::Result;
        ArchiveRead(int fd, const std::vector<std::string> &names,
                    size_t file_limit, size_t raw_limit,
                    const std::string &manifest_entry = "manifest.json");
        ~ArchiveRead();
        ArchiveRead(const ArchiveRead &) = delete;
        ArchiveRead &operator=(const ArchiveRead &) = delete;
        Result step();
        const Checkpoint &parts() const;
        const std::string &manifest() const;
        // Exact owned archive image used for decoding; complete results only.
        bool identity(std::string &sha256,uint64_t &size) const;
    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    // Internal ZIP decoding only, never component mutation. Exact names supplied
    // by native manifest admission; outputs unchanged on any failure.
    static bool readCaptureArchive(int fd, const std::vector<std::string> &names,
                    Checkpoint &parts, std::string &manifest, size_t file_limit,
                    size_t raw_limit);
    enum class ArchivePublication { denied, published, published_cleanup_failed,
                                    published_durability_unknown,
                                    published_cleanup_failed_durability_unknown };
    // Caller holds exclusive staging/root ownership. Both are basenames under
    // an admitted directory FD; publish never replaces an existing destination.
    static ArchivePublication publishCaptureArchive(int root_fd, int staging_fd,
                            const std::string &staging, const std::string &name,
                            size_t file_limit);



    // Admitted native save pipeline. Caller holds stopped-machine lease and
    // owns root/staging FDs/names through terminal settlement. No authority is
    // acquired here. One stage/component per emulator service turn.
    class ArchiveSave {
    public:
        enum class Stage { serialize, metadata, write, verify, publish, done };
        enum class Result { pending, saved, failed, canceled };
        ArchiveSave(SaveState &owner, int root_fd, int staging_fd,
                    const std::string &staging, const std::string &name,
                    const std::string &manifest, size_t file_limit, size_t raw_limit);
        // Metadata is constructed only from the completed stable capture. Called
        // once on a separate native turn, never from admission or a serializer.
        using ManifestBuilder = std::function<bool(const Checkpoint &, std::string &)>;
        ArchiveSave(SaveState &owner, int root_fd, int staging_fd,
                    const std::string &staging, const std::string &name,
                    ManifestBuilder builder, size_t file_limit, size_t raw_limit,
                    const std::string &manifest_entry = "manifest.dyls");
        ~ArchiveSave();
        ArchiveSave(const ArchiveSave &) = delete;
        ArchiveSave &operator=(const ArchiveSave &) = delete;
        Result step();
        void cancel(); // observed only between native stages
        Stage stage() const;
        ArchivePublication publication() const;
    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    bool isEmpty(size_t slot) const;
    void removeState(size_t slot) const;
    std::string getName(size_t slot, bool nl=false) const;

    //initialization: register relevant components on program startup
    // A prepared, transaction-owned one-use installer. Native owners override
    // preparation where resource retention is required. The base adapter only
    // retains validated bytes; it does NOT certify native resource staging.
    struct FileInstallStage {
        virtual ~FileInstallStage() noexcept = default;
        virtual bool commit() = 0;
    };
    struct Component
    {
        virtual ~Component() noexcept = default;
        virtual void getBytes(std::ostream& stream) = 0;
        virtual void setBytes(std::istream& stream) = 0;
        // Strict capture is opt-in, independently of schema/readiness claims.
        // Never dispatch to a legacy serializer (which may contain native state
        // or have effects) merely because an owner omitted its strict encoder.
        virtual void getFileBytes(std::ostream& stream) { stream.setstate(std::ios::failbit); }
        // Strict decoders must validate the complete record before any mutation.
        // Default denies: legacy setBytes is not a file-schema validator.
        // Zero means no declared strict schema. A nonzero ID alone does not
        // qualify a payload: fileStateRejection must also permit this capture.
        virtual uint32_t fileSchema() const { return 0; }
        // Description capability is separate from strict payload qualification.
        // Unknown owners deny, never invent a one-record/one-device descriptor.
        virtual bool describeFileMachine(FileMachineDescription&) const { return false; }

        virtual bool validateFileBytes(const std::string&) const { return false; }
        virtual bool installFileBytes(const std::string&) { return false; }
        virtual std::unique_ptr<FileInstallStage> prepareFileInstall(const std::string&);
        // Immutable completed capture dependencies, before publication. This
        // does not replace each owner's native qualification/record validation.
        virtual bool validateCapturedFiles(const std::map<std::string,std::string>&) const { return true; }


        // Strict file persistence must be certified by the component's actual
        // logical payload owner, never inferred from a healthy legacy stream.
        // Empty means supported now; otherwise return a stable readiness reason.
        virtual const char *fileStateRejection() const { return "strict_payload_unqualified"; }
        // Cheap held-capture policy check AFTER full qualification. May omit
        // payload traversal only: caller retains an unchanged stopped machine,
        // immutable validated bytes and exact schema/registry. Default preserves
        // full readiness for owners without that explicit separation.
        virtual const char *fileCaptureRetentionRejection() const { return fileStateRejection(); }


    };

    std::vector<std::string> componentNames() const {
        std::vector<std::string> result;
        for (const auto &item : components) result.push_back(item.first);
        return result;
    }

    std::vector<std::string> fileStateRejections() const {
        std::vector<std::string> reasons;
        if(duplicate_component_identity)reasons.push_back("duplicate_component_identity");
        for(const auto &item : components) {
            const char *reason=item.second.comp.fileStateRejection();
            if(!reason)reason="strict_payload_unqualified";
            if(!*reason && !item.second.comp.fileSchema())
                reason="strict_component_schema_unavailable";
            if(*reason)reasons.push_back(item.first+":"+reason);
        }
        return reasons;
    }

    void registerComponent(const std::string& uniqueName, Component& comp); //comp must have global lifetime!

private:
    bool encodeFileManifest(const FileManifestIdentity&, const Checkpoint&,
                            std::string&, bool validate_payloads) const;
    SaveState() {}
    SaveState(const SaveState&);
    SaveState& operator=(const SaveState&);

    struct CompData
    {
        CompData(Component& cmp) : comp(cmp) {}
        Component& comp;
    };

    typedef std::map<std::string, CompData> CompEntry;
    CompEntry components;
    bool duplicate_component_identity=false;
};


//some helper functions
template <class T>
void writePOD(std::ostream& stream, const T& data);

template <class T>
void readPOD(std::istream& stream, T& data);

void writeString(std::ostream& stream, const std::string& data);
void readString(std::istream& stream, std::string& data);


//Implementation of SaveState::Component for saving POD types only
class SerializeGlobalPOD : public SaveState::Component
{
public:
    SerializeGlobalPOD(const std::string& compName)
    {
        SaveState::instance().registerComponent(compName, *this);
    }

    template <class T>
    void registerPOD(T& pod) //register POD for serialization
    {
        podRef.push_back(POD(pod));
    }

protected:
    void getBytes(std::ostream& stream) override
    {
        for (auto& x : podRef) { WriteGlobalPOD(stream, x); }
    }

    void setBytes(std::istream& stream) override
    {
        for (auto& x : podRef) { ReadGlobalPOD(stream, x); }
    }


private:
    struct POD
    {
        template <class T>
        POD(T& pod) : address(&pod), size(sizeof(T)) {}
        void* address;
        size_t size;
    };

    static inline void WriteGlobalPOD(std::ostream& stream, const POD& data)
    {
        stream.write(static_cast<const char*>(data.address), data.size);
    }

    static inline void ReadGlobalPOD(std::istream& stream, POD& data)
    {
        stream.read(static_cast<char*>(data.address), data.size);
    }

    std::vector<POD> podRef;
};

//---------------- inline implementation -------------------------
template <class T>
inline
void writePOD(std::ostream& stream, const T& data)
{
    stream.write(reinterpret_cast<const char*>(&data), sizeof(T));
}


template <class T>
inline
void readPOD(std::istream& stream, T& data)
{
    stream.read(reinterpret_cast<char*>(&data), sizeof(T));
}


inline
void writeString(std::ostream& stream, const std::string& data)
{
    const size_t stringSize = data.size();
    writePOD(stream, stringSize);
    stream.write(data.c_str(), stringSize * sizeof(std::string::value_type));
}


inline
void readString(std::istream& stream, std::string& data)
{
    size_t stringSize = 0;
    readPOD(stream, stringSize);
    data.resize(stringSize);
    stream.read(&data[0], stringSize * sizeof(std::string::value_type));
}
#endif //SAVE_STATE_H_INCLUDED

#if defined (WIN32)
int _wmkdir_p(const wchar_t *pathname);
#else
int mkdir_p(const char *pathname, mode_t mode);
#endif

#if defined(C_HAVE_DUKTAPE)
# include "duktape.h"

extern duk_context *js_heap;
#endif

