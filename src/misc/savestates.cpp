#include <stdio.h>
#include <cerrno>
#if defined(unix) || defined(__APPLE__)
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include "../hardware/capture_sha256.h"
#endif
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <assert.h>
#include <string>
#include <cstring>
#include <fstream>
#include "SDL.h"
#include "menu.h"
#include "shell.h"
#include "../debug/debug_lua.h"
#include "cross.h"
#include "render.h"
#include "mapper.h"
#include "control.h"
#include "logging.h"
#include "mixer.h"
#include "build_timestamp.h"
#ifdef WIN32
#include "direct.h"
#endif
#if defined (__OpenBSD__) || defined (__APPLE__)
#else
#include <malloc.h>
#endif
#if defined(unix) || defined(__APPLE__)
# include <utime.h>
#endif

#define MAXU32 0xffffffff
#include "zip.h"
#include "unzip.h"
#include "../hardware/capture_sha256.h"
#include "ioapi.h"
#include "vs/zlib/contrib/minizip/zip.c"
#include "vs/zlib/contrib/minizip/unzip.c"
#include "vs/zlib/contrib/minizip/ioapi.c"
#include "zipcppstdbuf.h"
#if !defined(HX_DOS)
#include "../libs/tinyfiledialogs/tinyfiledialogs.h"
#endif

#ifdef C_SDL2
extern SDL_AudioDeviceID SDL2_AudioDevice; /* valid IDs are 2 or higher, 1 for compat, 0 is never a valid ID */
#endif

extern unsigned int page;
extern int autosave_last[10], autosave_count;
extern std::string autosave_name[10], savefilename;
extern bool use_save_file, clearline, dos_kernel_disabled;
bool auto_save_state=false;
bool noremark_save_state = false;
bool force_load_state = false;
std::string saveloaderr="";
void refresh_slots(void);
void GFX_LosingFocus(void), GFX_ReleaseMouse(void), MAPPER_ReleaseAllKeys(void), resetFontSize(void);
bool systemmessagebox(char const * aTitle, char const * aMessage, char const * aDialogType, char const * aIconType, int aDefaultButton);
extern std::string working_dir;

namespace
{
	std::string getTime(bool date=false)
	{
		const time_t current = time(NULL);
		tm* timeinfo;
		timeinfo = localtime(&current); //convert to local time
		char buffer[80];
		if (date)
			::strftime(buffer, 80, "%Y-%m-%d %H:%M", timeinfo);
		else
			::strftime(buffer, 50, "%H:%M:%S", timeinfo);
		return buffer;
	}

	std::string getType() {
		switch (machine) {
			case MCH_HERC:
				return "MCH_HERC";
			case MCH_CGA:
				return "MCH_CGA";
			case MCH_OLIVETTI:
				return "MCH_OLIVETTI";
			case MCH_3270PC:
				return "MCH_3270PC";
			case MCH_TANDY:
				return "MCH_TANDY";
			case MCH_PCJR:
				return "MCH_PCJR";
			case MCH_EGA:
				return "MCH_EGA";
			case MCH_VGA:
				return "MCH_VGA";
			case MCH_AMSTRAD:
				return "MCH_AMSTRAD";
			case MCH_PC98:
				return "MCH_PC98";
			case MCH_FM_TOWNS:
				return "MCH_FM_TOWNS";
			case MCH_MCGA:
				return "MCH_MCGA";
			case MCH_MDA:
				return "MCH_MDA";
			default:
				return "MCH_OTHER";
		}
	}

	size_t GetGameState();

	class SlotPos
	{
		public:
			SlotPos() : slot(0) {}

			void next()
			{
				++slot;
				slot %= SaveState::SLOT_COUNT*SaveState::MAX_PAGE;
				if (page!=GetGameState()/SaveState::SLOT_COUNT) {
					page=(unsigned int)GetGameState()/SaveState::SLOT_COUNT;
					refresh_slots();
				}
			}

			void previous()
			{
				slot += SaveState::SLOT_COUNT*SaveState::MAX_PAGE - 1;
				slot %= SaveState::SLOT_COUNT*SaveState::MAX_PAGE;
				if (page!=GetGameState()/SaveState::SLOT_COUNT) {
					page=(unsigned int)GetGameState()/SaveState::SLOT_COUNT;
					refresh_slots();
				}
			}

			void set(int value)
			{
				slot = value;
			}

			operator size_t() const
			{
				return slot;
			}
		private:
			size_t slot;
	};

	SlotPos currentSlot;

	void notifyError(const std::string& message, bool log=true)
	{
		if (log) LOG_MSG("%s",message.c_str());
		systemmessagebox("Error",message.c_str(),"ok","error", 1);
	}

	size_t GetGameState(void) {
		return currentSlot;
	}

	void SetGameState(int value) {
		char name[6]="slot0";
		name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
		mainMenu.get_item(name).check(false).refresh_item(mainMenu);
		currentSlot.set(value);
		if (page!=currentSlot/SaveState::SLOT_COUNT) {
			page=(unsigned int)(currentSlot/SaveState::SLOT_COUNT);
			refresh_slots();
		}
		name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
		mainMenu.get_item(name).check(true).refresh_item(mainMenu);
		const bool emptySlot = SaveState::instance().isEmpty(currentSlot);
		LOG_MSG("Active save slot: %d %s", (int)currentSlot + 1,  emptySlot ? "[Empty]" : "");
	}

	void SaveGameState(bool pressed) {
		if (!pressed) return;

		GFX_LosingFocus();

		try
		{
			//LOG_MSG("Saving state to slot: %d", (int)currentSlot + 1);
			SaveState::instance().save(currentSlot);
			if (page!=GetGameState()/SaveState::SLOT_COUNT)
				SetGameState((int)currentSlot);
			else
				refresh_slots();
		}
		catch (const SaveState::Error& err)
		{
			notifyError(err);
		}
	}


	void LoadGameState(bool pressed) {
		if (!pressed) return;

		//    if (SaveState::instance().isEmpty(currentSlot))
		//    {
		//        LOG_MSG("[%s]: State %d is empty!", getTime().c_str(), currentSlot + 1);
		//        return;
		//    }

		try
		{
			//LOG_MSG("Loading state from slot: %d", (int)currentSlot + 1);
			SaveState::instance().load(currentSlot);
#if defined(USE_TTF)
			if (ttf.inUse) resetFontSize();
#endif
		}
		catch (const SaveState::Error& err)
		{
			notifyError(err);
		}
	}

	void NextSaveSlot(bool pressed) {
		if (!pressed) return;

		char name[6]="slot0";
		name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
		mainMenu.get_item(name).check(false).refresh_item(mainMenu);
		currentSlot.next();
		if (currentSlot/SaveState::SLOT_COUNT==page) {
			name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
			mainMenu.get_item(name).check(true).refresh_item(mainMenu);
		}

		const bool emptySlot = SaveState::instance().isEmpty(currentSlot);
		LOG_MSG("Active save slot: %d %s", (int)currentSlot + 1, emptySlot ? "[Empty]" : "");
	}

	void PreviousSaveSlot(bool pressed) {
		if (!pressed) return;

		char name[6]="slot0";
		name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
		mainMenu.get_item(name).check(false).refresh_item(mainMenu);
		currentSlot.previous();
		if (currentSlot/SaveState::SLOT_COUNT==page) {
			name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
			mainMenu.get_item(name).check(true).refresh_item(mainMenu);
		}

		const bool emptySlot = SaveState::instance().isEmpty(currentSlot);
		LOG_MSG("Active save slot: %d %s", (int)currentSlot + 1, emptySlot ? "[Empty]" : "");
	}

	void LastAutoSaveSlot(bool pressed) {
		if (!pressed) return;
		int index=0;
		for (int i=1; i<10&&i<=autosave_count; i++) if (autosave_name[i].size()&&!strcasecmp(RunningProgram.c_str(), autosave_name[i].c_str())) index=i;
		if (autosave_last[index]<1) return;

		char name[6]="slot0";
		name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
		mainMenu.get_item(name).check(false).refresh_item(mainMenu);
		currentSlot.set(autosave_last[index]-1);
		if (page!=currentSlot/SaveState::SLOT_COUNT) {
			page=(unsigned int)(currentSlot/SaveState::SLOT_COUNT);
			refresh_slots();
		}
		name[4]='0'+(char)(currentSlot%SaveState::SLOT_COUNT);
		mainMenu.get_item(name).check(true).refresh_item(mainMenu);

		const bool emptySlot = SaveState::instance().isEmpty(currentSlot);
		LOG_MSG("Active save slot: %d %s", (int)currentSlot + 1, emptySlot ? "[Empty]" : "");
	}
}

std::string GetPlatform(bool save) {
	char platform[30];
	strcpy(platform, 
#if defined(HX_DOS)
			"DOS "
#elif defined(__MINGW32__)
			"MinGW "
#elif defined(WIN32)
			"Windows "
#elif defined(LINUX)
			"Linux "
#elif unix
			"Unix "
#elif defined(MACOSX)
			"macOS "
#elif defined(OS2)
			"OS/2 "
#else
			save?"Other ":""
#endif
	      );
	if (!save) strcat(platform, (std::string(SDL_STRING)+", ").c_str());
#if defined(_M_X64) || defined (_M_AMD64) || defined (_M_ARM64) || defined (_M_IA64) || defined(__ia64__) || defined(__LP64__) || defined(_WIN64) || defined(__x86_64__) || defined(__aarch64__) || defined(__powerpc64__)
	strcat(platform, "64");
#else
	strcat(platform, "32");
#endif
	strcat(platform, save?"-bit build":"-bit");
	return std::string(platform);
}

size_t GetGameState_Run(void) { return GetGameState(); }
void SetGameState_Run(int value) { SetGameState(value); }
void SaveGameState_Run(void) { SaveGameState(true); }
void LoadGameState_Run(void) { LoadGameState(true); }
void NextSaveSlot_Run(void) { NextSaveSlot(true); }
void PreviousSaveSlot_Run(void) { PreviousSaveSlot(true); }
void LastAutoSaveSlot_Run(void) { LastAutoSaveSlot(true); }

void ShowStateInfo(bool pressed) {
	if (!pressed) return;
	std::string message = "Save to: "+(use_save_file&&savefilename.size()?"File "+savefilename:"Slot "+std::to_string(GetGameState_Run()+1))+"\n"+SaveState::instance().getName(GetGameState_Run(), true);
	systemmessagebox("Saved state information", message.c_str(), "ok","info", 1);
}

void AddSaveStateMapper() {
	DOSBoxMenu::item *item;
	MAPPER_AddHandler(SaveGameState, MK_s, MMODHOST,"savestate","Save state", &item);
	item->set_text("Save state");
	MAPPER_AddHandler(LoadGameState, MK_l, MMODHOST,"loadstate","Load state", &item);
	item->set_text("Load state");
	MAPPER_AddHandler(ShowStateInfo, MK_nothing, 0,"showstate","Display state info", &item);
	item->set_text("Display state information");
	MAPPER_AddHandler(PreviousSaveSlot, MK_comma, MMODHOST,"prevslot","Previous save slot", &item);
	item->set_text("Select previous slot");
	MAPPER_AddHandler(NextSaveSlot, MK_period, MMODHOST,"nextslot","Next save slot", &item);
	item->set_text("Select next slot");
}

#ifndef WIN32
char* itoa(int value, char* str, int radix) {
	/**
	 * C++ version 0.4 char* style "itoa":
	 * Written by LukÃ¡s Chmela
	 * Released under GPLv3.
	 */
	// check that the radix if valid
	if (radix < 2 || radix > 36) { *str = '\0'; return str; }

	char* ptr = str, *ptr1 = str, tmp_char;
	int tmp_value;

	do {
		tmp_value = value;
		value /= radix;
		*ptr++ = "zyxwvutsrqponmlkjihgfedcba9876543210123456789abcdefghijklmnopqrstuvwxyz" [35 + (tmp_value - value * radix)];
	} while ( value );

	// Apply negative sign
	if (tmp_value < 0) *ptr++ = '-';
	*ptr-- = '\0';
	while(ptr1 < ptr) {
		tmp_char = *ptr;
		*ptr--= *ptr1;
		*ptr1++ = tmp_char;
	}
	return str;
}
#endif

SaveState& SaveState::instance() {
	static SaveState singleton;
	return singleton;
}

namespace {
// Enforce the aggregate raw-byte quota while serializers write, not only after
// an unbounded ostringstream allocation. A serializer that ignores stream errors
// still cannot grow this buffer past the admitted remainder.
class CaptureBuffer final : public std::streambuf {
public:
    explicit CaptureBuffer(size_t limit_) : limit(limit_) {}
    std::string take() { return std::move(data); }
    bool exceeded() const { return rejected; }
protected:
    std::streamsize xsputn(const char *source, std::streamsize count) override {
        if (count <= 0) return 0;
        const size_t available = limit - data.size();
        const size_t amount = std::min(static_cast<size_t>(count), available);
        if (amount != static_cast<size_t>(count)) rejected = true;
        data.append(source, amount);
        return static_cast<std::streamsize>(amount);
    }
    int_type overflow(int_type value) override {
        if (traits_type::eq_int_type(value, traits_type::eof()))
            return traits_type::not_eof(value);
        if (data.size() == limit) {
            rejected = true;
            return traits_type::eof();
        }
        data.push_back(traits_type::to_char_type(value));
        return value;
    }
private:
    size_t limit;
    bool rejected = false;
    std::string data;
};
}

#if defined(unix) || defined(__APPLE__)
struct CaptureZipFD {
    int fd;
    uint64_t limit, position = 0;
    bool opened = false, failed = false;
    const std::string *snapshot = nullptr;
};
namespace {
voidpf ZCALLBACK captureZipOpen(voidpf opaque, const void *, int mode)
{
    auto &file = *static_cast<CaptureZipFD *>(opaque);
    if (file.opened || !(mode & ZLIB_FILEFUNC_MODE_WRITE)) return nullptr;
    file.opened = true;
    return opaque;
}
uLong ZCALLBACK captureZipRead(voidpf opaque, voidpf, void *, uLong)
{
    static_cast<CaptureZipFD *>(opaque)->failed = true;
    return 0;
}
uLong ZCALLBACK captureZipWrite(voidpf opaque, voidpf, const void *data, uLong count)
{
    auto &file = *static_cast<CaptureZipFD *>(opaque);
    if (file.failed || file.position > file.limit || count > file.limit-file.position) {
        file.failed = true;
        return 0;
    }
    size_t written = 0;
    while (written < count) {
        const auto result = pwrite(file.fd, static_cast<const char *>(data)+written,
                                   count-written, static_cast<off_t>(file.position));
        if (result < 0 && errno == EINTR) continue;
        if (result <= 0) { file.failed = true; break; }
        written += static_cast<size_t>(result);
        file.position += static_cast<uint64_t>(result);
    }
    return static_cast<uLong>(written);
}
ZPOS64_T ZCALLBACK captureZipTell(voidpf opaque, voidpf)
{
    return static_cast<CaptureZipFD *>(opaque)->position;
}
long ZCALLBACK captureZipSeek(voidpf opaque, voidpf, ZPOS64_T offset, int origin)
{
    auto &file = *static_cast<CaptureZipFD *>(opaque);
    uint64_t base = 0;
    if (origin == ZLIB_FILEFUNC_SEEK_CUR) base = file.position;
    else if (origin == ZLIB_FILEFUNC_SEEK_END) {
        struct stat info;
        if (fstat(file.fd, &info) || info.st_size < 0) { file.failed = true; return -1; }
        base = static_cast<uint64_t>(info.st_size);
    } else if (origin != ZLIB_FILEFUNC_SEEK_SET) { file.failed = true; return -1; }
    if (base > file.limit || offset > file.limit-base) { file.failed = true; return -1; }
    file.position = base+offset;
    return 0;
}
int ZCALLBACK captureZipClose(voidpf, voidpf) { return 0; } // caller owns FD
int ZCALLBACK captureZipError(voidpf opaque, voidpf)
{
    return static_cast<CaptureZipFD *>(opaque)->failed ? 1 : 0;
}
bool captureEntryName(const std::string &name)
{
    if (name.empty() || name.size() > 128 || (name == "manifest.json" || name == "manifest.dyls")) return false;
    for (unsigned char byte : name)
        if (!((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
              (byte >= '0' && byte <= '9') || byte == '_' || byte == '-' || byte == ' ')) return false;
    return true;
}
}
#endif

#if defined(unix) || defined(__APPLE__)

bool SaveState::registeredFileComponentRecords(const Checkpoint &parts, std::string &out) const
{
    if(duplicate_component_identity || parts.size()!=components.size())return false;
    std::map<std::string,uint32_t> schemas;
    for(const auto &entry:components) {
        if(parts.find(entry.first)==parts.end())return false;
        const auto &component=entry.second.comp;
        const char *reason=component.fileStateRejection();
        const uint32_t schema=component.fileSchema();
        if(!reason || *reason || !schema)return false;
        schemas.emplace(entry.first,schema);
    }
    // Manifest descriptors certify completed strict bytes, not just matching
    // names and readiness labels. Validate payload and cross-owner coherence
    // before producing any caller-visible record array.
    for(const auto &entry:components) {
        const auto &component=entry.second.comp;
        if(!component.validateFileBytes(parts.at(entry.first)) ||
           !component.validateCapturedFiles(parts))return false;
    }
    // Validation hooks may discover qualification loss; do not stamp stale
    // schema/readiness after they return.
    for(const auto &entry:components) {
        const auto &component=entry.second.comp;
        const char *reason=component.fileStateRejection();
        if(!reason || *reason || component.fileSchema()!=schemas.at(entry.first))return false;
    }
    if(duplicate_component_identity)return false;
    return fileComponentRecords(parts,schemas,out);
}

namespace {
bool manifestText(const std::string &s) {
    // Strict UTF-8 scalar sequences, without embedded NUL.
    size_t i=0;
    while(i<s.size()) {
        const unsigned c=static_cast<unsigned char>(s[i++]);
        if(!c)return false;
        if(c<128)continue;
        unsigned rest=0,cp=0,min=0;
        if(c>=0xc2 && c<=0xdf){rest=1;cp=c&31;min=128;}
        else if(c>=0xe0 && c<=0xef){rest=2;cp=c&15;min=2048;}
        else if(c>=0xf0 && c<=0xf4){rest=3;cp=c&7;min=65536;}
        else return false;
        if(rest>s.size()-i)return false;
        while(rest--){unsigned x=static_cast<unsigned char>(s[i++]);if((x&192)!=128)return false;cp=(cp<<6)|(x&63);}
        if(cp<min || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff))return false;
    }
    return true;
}
bool manifestRelative(const std::string &s) {
    if(s.empty() || !manifestText(s) || s.front()=='/' || s.back()=='/' || s.find('\\')!=std::string::npos)return false;
    size_t at=0;
    while(at<s.size()) {
        const size_t end=s.find('/',at);
        const auto part=s.substr(at,end==std::string::npos?s.size()-at:end-at);
        if(part.empty() || part=="." || part=="..")return false;
        if(end==std::string::npos)break;
        at=end+1;
    }
    return true;
}
}
namespace {
struct ManifestFD {
    int fd;
    explicit ManifestFD(int value):fd(value){}
    ~ManifestFD(){if(fd>=0)close(fd);}
};
bool manifestSameFile(const struct stat &a,const struct stat &b) {
    return a.st_dev==b.st_dev && a.st_ino==b.st_ino && a.st_mode==b.st_mode &&
           a.st_size==b.st_size && a.st_mtime==b.st_mtime && a.st_ctime==b.st_ctime &&
#if defined(__APPLE__)
           a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec && a.st_ctimespec.tv_nsec==b.st_ctimespec.tv_nsec;
#else
           a.st_mtim.tv_nsec==b.st_mtim.tv_nsec && a.st_ctim.tv_nsec==b.st_ctim.tv_nsec;
#endif
}
bool manifestWalk(int directory,const std::string &prefix,
                  const std::function<bool()> &stop,
                  std::vector<SaveState::FileManifestFile> &files) {
    if(stop())return false;
    struct stat before,after;
    if(fstat(directory,&before) || !S_ISDIR(before.st_mode))return false;
    // Independent directory stream offset; never consume the caller's FD cursor.
    const int copy=openat(directory,".",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(copy<0)return false;
    DIR *raw=fdopendir(copy);
    if(!raw){close(copy);return false;}
    std::unique_ptr<DIR,int(*)(DIR*)> stream(raw,closedir);
    while(true) {
        if(stop())return false;
        errno=0;const auto entry=readdir(raw);
        if(!entry){if(errno)return false;break;}
        const std::string name=entry->d_name;
        if(name=="." || name=="..")continue;
        if(!manifestRelative(name) || name.find('/')!=std::string::npos)return false;
        const std::string relative=prefix+name;
        // DYLS metadata itself is bounded; avoid accumulating impossible records.
        if(relative.size()>65536)return false;
        struct stat seen;
        if(fstatat(directory,name.c_str(),&seen,AT_SYMLINK_NOFOLLOW))return false;
        if(!S_ISREG(seen.st_mode) && !S_ISDIR(seen.st_mode))return false;
        ManifestFD file(openat(directory,name.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
        if(file.fd<0)return false;
        struct stat opened;
        if(fstat(file.fd,&opened) || !manifestSameFile(seen,opened))return false;
        if(S_ISDIR(opened.st_mode)) {
            if(!manifestWalk(file.fd,relative+"/",stop,files))return false;
        } else {
            if(files.size()>=256 || opened.st_size<0)return false;
            CapturePNG::SHA256 hash;uint8_t block[65536];uint64_t total=0;
            while(true) {
                if(stop())return false;
                const auto got=read(file.fd,block,sizeof(block));
                if(got<0){if(errno==EINTR)continue;return false;}
                if(!got)break;
                total+=static_cast<uint64_t>(got);
                if(total>static_cast<uint64_t>(opened.st_size))return false;
                hash.update(block,static_cast<size_t>(got));
            }
            if(total!=static_cast<uint64_t>(opened.st_size))return false;
            char hex[65];hash.finish(hex);std::string digest;
            auto nibble=[](char c){return c<='9'?c-'0':c-'a'+10;};
            for(unsigned i=0;i<64;i+=2)digest.push_back(char((nibble(hex[i])<<4)|nibble(hex[i+1])));
            files.push_back({relative,digest,total});
        }
        struct stat final_fd,final_name;
        if(fstat(file.fd,&final_fd) || fstatat(directory,name.c_str(),&final_name,AT_SYMLINK_NOFOLLOW) ||
           !manifestSameFile(opened,final_fd) || !manifestSameFile(opened,final_name))return false;
    }
    return !stop() && !fstat(directory,&after) && manifestSameFile(before,after);
}
}
bool SaveState::captureFileManifestDrive(uint8_t letter,const std::string &path,
        const std::function<bool()> &stop,FileManifestDrive &out)
{
    if(!stop || letter<'A' || letter>'Z' || path.empty() || path.front()!='/' ||
       !manifestText(path))return false;
    char *canonical=realpath(path.c_str(),nullptr);
    if(!canonical)return false;
    const std::string resolved=canonical;free(canonical);
    if(resolved!=path || stop())return false;
    ManifestFD directory(open(path.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
    if(directory.fd<0)return false;
    FileManifestDrive value;value.letter=letter;value.host_path=path;
    if(!manifestWalk(directory.fd,"",stop,value.files))return false;
    std::sort(value.files.begin(),value.files.end(),[](const FileManifestFile &a,const FileManifestFile &b){return a.path<b.path;});
    struct stat named,opened;
    if(lstat(path.c_str(),&named) || fstat(directory.fd,&opened) || !manifestSameFile(named,opened) || stop())return false;
    out=std::move(value);return true;
}

bool SaveState::validateFileManifestDrive(const FileManifestDrive &expected,
                                         const std::function<bool()> &stop)
{
    FileManifestDrive current;
    if(!captureFileManifestDrive(expected.letter,expected.host_path,stop,current) ||
       current.files.size()!=expected.files.size())return false;
    for(size_t i=0;i<current.files.size();++i) {
        const auto &a=current.files[i];const auto &b=expected.files[i];
        if(a.path!=b.path || a.size!=b.size || a.sha256!=b.sha256)return false;
    }
    return true;
}

bool SaveState::resolveFileManifestProgram(const std::string &program,
        const std::vector<FileManifestDrive> &drives,std::string &sha256)
{
    if(program.size()<4 || program[0]<'A' || program[0]>'Z' || program[1]!=':' ||
       (program[2]!='/' && program[2]!='\\') || !manifestText(program))return false;
    std::string path=program.substr(3);
    std::replace(path.begin(),path.end(),'\\','/');
    if(!manifestRelative(path))return false;
    unsigned previous=0;const FileManifestFile *match=nullptr;
    if(drives.empty() || drives.size()>26)return false;
    for(const auto &drive:drives) {
        if(drive.letter<'A' || drive.letter>'Z' || drive.letter<=previous)return false;
        previous=drive.letter;
        std::string last;
        // DOS paths are case-insensitive. Exact host spelling alone cannot
        // certify an unambiguous external executable/dependency namespace.
        // Include directory prefixes: DATA/a and data/b conflict even though
        // their complete file names are different. Do not choose an alias.
        std::map<std::string,std::pair<std::string,bool>> guest_names;
        for(const auto &file:drive.files) {
            size_t end=0;
            do {
                end=file.path.find('/',end);
                const std::string native=file.path.substr(0,end);
                std::string folded=native;
                for(char &c:folded)if(c>='a' && c<='z')c=char(c-'a'+'A');
                const bool directory=end!=std::string::npos;
                const auto inserted=guest_names.emplace(folded,std::make_pair(native,directory));
                if(!inserted.second && (inserted.first->second.first!=native ||
                   inserted.first->second.second!=directory))return false;
                if(end==std::string::npos)break;
                ++end;
            }while(true);
            if(!manifestRelative(file.path) || file.sha256.size()!=32 ||
               (!last.empty() && file.path<=last))return false;
            last=file.path;
            if(drive.letter==static_cast<unsigned char>(program[0]) && file.path==path)match=&file;
        }
    }
    if(!match)return false;
    std::string value=match->sha256;sha256.swap(value);return true;
}

bool SaveState::bootstrapFileDependencies(const FileManifestIdentity &id)
{
    if(id.machine.profile!="exec-real-ro.bootstrap1" || id.drives.empty() ||
       id.drives.size()>8)return false;
    // Description support is not external-resource persistence support. Current
    // archives inventory guest drives/program bytes only; they do not inventory
    // printer fonts, host output jobs or file-port action executables. Refuse
    // these owners even when source/destination labels and paths match. This
    // must precede payload callbacks and cannot be waived by muting output.
    for(const auto &owner:id.machine.owners)
        if(owner.model=="dosbox-x.printer-service" ||
           owner.model=="dosbox-x.parallel.file")return false;
    // Dormant service has no engine/font/output job yet. Its explicit model is
    // emitted only after native no-engine preparation succeeds; do not extend
    // this exception to the general printer-service model.
    for(const auto &owner:id.machine.owners)
        if(owner.model=="dosbox-x.parallel.printer-redirection"){
            bool dormant=false;
            for(const auto &service:id.machine.owners)
                if(service.instance=="printer0" && service.model=="dosbox-x.dormant-printer-service" &&
                   service.model_schema==3 && !service.hardware)dormant=true;
            if(!dormant)return false;
        }
    // Bounded first consumer uses names with no generated DOS short aliases,
    // codepage translation, device names or trailing-dot/space normalization.
    auto component=[](const std::string &name) {
        const size_t dot=name.find('.');
        const std::string stem=name.substr(0,dot);
        if(stem.empty() || stem.size()>8 ||
           (dot!=std::string::npos && (dot+1==name.size() || name.size()-dot-1>3 ||
                                     name.find('.',dot+1)!=std::string::npos)))return false;
        for(char c:name)if(!((c>='A' && c<='Z') || (c>='0' && c<='9') || c=='_' || c=='.'))return false;
        if(stem=="CON" || stem=="PRN" || stem=="AUX" || stem=="NUL" || stem=="CLOCK$" ||
           (stem.size()==4 && (stem.substr(0,3)=="COM" || stem.substr(0,3)=="LPT") &&
            stem[3]>='1' && stem[3]<='9'))return false;
        return true;
    };
    // Same cumulative inventory bound as DYLS encoding, before namespace maps
    // or program resolution. Identity preparation must not certify an inventory
    // that the completed-capture manifest can never represent.
    size_t total_files=0;
    for(const auto &drive:id.drives) {
        if(drive.files.size()>256-total_files)return false;
        total_files+=drive.files.size();
    }
    for(const auto &drive:id.drives)for(const auto &file:drive.files) {
        size_t begin=0;
        do {
            const size_t end=file.path.find('/',begin);
            if(!component(file.path.substr(begin,end==std::string::npos?end:end-begin)))return false;
            if(end==std::string::npos)break;
            begin=end+1;
        }while(true);
    }
    std::string digest;
    return resolveFileManifestProgram(id.program,id.drives,digest) &&
        digest==id.program_sha256;
}

static bool machineIdentifier(const std::string &v) {
        if(v.empty() || v.size()>128)return false;
        for(unsigned char c:v)if(!((c>='a'&&c<='z') || (c>='A'&&c<='Z') ||
            (c>='0'&&c<='9') || c=='_' || c=='-' || c=='.' || c=='/'))return false;
        return true;
}

bool SaveState::fileMachineProfileKnown(const std::string &profile)
{
    return profile=="exec-real-ro.lean1" || profile=="exec-real-ro.bootstrap1";
}

// This is an explicit versioned catalogue, not a factory or a registry-derived
// allowlist (which would accept an unknown model merely because it described itself).
bool SaveState::bootstrapFileMachineCatalogue(const FileMachineDescription &machine)
{
    if(machine.schema!=1 || machine.profile!="exec-real-ro.bootstrap1" ||
       machine.owners.size()>64)return false;
    struct Model {const char *instance,*model;uint32_t schema;bool hardware;};
    static const Model required[]={
        {"cpu0","dosbox-x.normal-x86",1,true},
        {"dos0","dosbox-x.builtin-dos",4,false},
        {"clipboard0","dosbox-x.dos-clipboard-device",2,false},
        {"fpu0","dosbox-x.x87",1,true},
        {"midi0","dosbox-x.none-midi-sink",1,false},
        {"parallelports","dosbox-x.parallel-ports",1,false},
        {"serialports","dosbox-x.serial-port-aggregate",1,false},
        {"opl0","dosbox-x.dbopl-opl3",1,true},
        {"sb0","dosbox-x.sb16",1,true},
        {"speaker0","dosbox-x.pc-speaker",1,true},
        {"mixer0","dosbox-x.logical-mixer",1,false},
        {"mpu0","dosbox-x.intelligent-mpu401",1,true},
        {"dma0","dosbox-x.at-8237-pair",1,true},
        {"rtc0","dosbox-x.mc146818",1,true},
        {"io0","dosbox-x.port-dispatch",2,false},
        {"gameport0","dosbox-x.disabled-joystick-gameport",1,true},
        {"keyboard0","dosbox-x.ibm-8042",1,true},
        {"pic0","dosbox-x.at-8259-pair",1,true},
        {"pit0","dosbox-x.ibm-8254",1,true},
        {"vga0","dosbox-x.ega-vga-core",1,true},
        {"renderer0","dosbox-x.logical-renderer",1,false},
        {"memory0","dosbox-x.logical-ram",1,true},
        {"mouse0","dosbox-x.dos-int33-mouse",1,false},
        {"ems0","dosbox-x.inactive-ems-service",1,false},
        {"xms0","dosbox-x.inactive-xms-service",1,false},
        {"int10_0","dosbox-x.video-bios-service",1,false},
        {"host_adapter0","dosbox-x.host-input-adapter",1,false}
    };
    std::map<std::string,bool> seen;
    for(const auto &owner:machine.owners) {
        if(!seen.emplace(owner.instance,true).second)return false;
        bool known=false;
        for(const auto &model:required)if(owner.instance==model.instance) {
            known=owner.model==model.model && owner.model_schema==model.schema &&
                owner.hardware==model.hardware;
            break;
        }
        // Optional already-described native ports/services. Their presence and
        // exact resolved resources/configuration must still match destination
        // canonical composition; this does not qualify their payloads.
        if(!known && owner.model_schema==1 && owner.hardware) {
            for(unsigned i=0;i<9;++i) {
                if(owner.instance=="uart"+std::to_string(i) &&
                   owner.model=="dosbox-x.16550-dummy")known=true;
                if(owner.instance=="lpt"+std::to_string(i+1) &&
                   (owner.model=="dosbox-x.parallel.file" ||
                    owner.model=="dosbox-x.parallel.printer-redirection"))known=true;
            }
        }
        if(!known && owner.instance=="printer0" && !owner.hardware &&
           (owner.model=="dosbox-x.printer-service" || owner.model=="dosbox-x.dormant-printer-service") && owner.model_schema==3)known=true;
        if(!known && owner.instance=="voodoo0" && owner.hardware && owner.model_schema==1 &&
           (owner.model=="dosbox-x.dormant-voodoo1-dual4" || owner.model=="dosbox-x.disabled-voodoo"))known=true;
        if(!known)return false;
    }
    for(const auto &model:required)if(!seen.count(model.instance))return false;
    // Closed typed configuration schemas for the core/input/audio owners.
    // Values not independently prescribed below still must equal actual native
    // destination composition. A new field requires deliberate schema adoption,
    // not silent acceptance because two endpoints both emitted it.
    auto fields=[&](const char *id,std::initializer_list<const char *> integers,
                    std::initializer_list<const char *> booleans,
                    std::initializer_list<const char *> texts={}) {
        std::map<std::string,FileMachineValue::Type> expected;
        for(const char *name:integers)expected.emplace(name,FileMachineValue::Type::unsigned_integer);
        for(const char *name:booleans)expected.emplace(name,FileMachineValue::Type::boolean);
        for(const char *name:texts)expected.emplace(name,FileMachineValue::Type::text);
        for(const auto &o:machine.owners)if(o.instance==id)for(const auto &v:o.configuration) {
            const auto slot=expected.find(v.name);
            if(slot==expected.end() || slot->second!=v.type ||
               (v.type!=FileMachineValue::Type::text && !v.text.empty()) ||
               (v.type==FileMachineValue::Type::text && v.number) ||
               (v.type==FileMachineValue::Type::boolean && v.number>1))return false;
            expected.erase(slot);
        }
        return expected.empty();
    };
    if(!fields("cpu0",{"architecture","cycles"},{"fpu_dispatch","lds_wraparound","lmsw_clear_pe","seg_limits","stack_mask_enter"}) ||
       !fields("dma0",{"extra_page_registers","page_register_writeonly","allow_decrement","isa_dma_128k_policy","primary_enabled","secondary_enabled"},{}) ||
       !fields("mouse0",{"adjust_x_i32_bits","adjust_y_i32_bits","mickey_threshold_i32_bits","assume_max_x","assume_max_y",
          "adjust_x_max_excess","adjust_y_max_excess","user_report_rate","hide_if_polling","hide_if_intsub","bios_ps2","vmware","ps2_callback_save_regs"},{}) ||
       !fields("mixer0",{"rate","blocksize","work_wrap","nosound","mute","swapstereo","sampleaccurate","dc_bias_adj",
          "prebuffer_samples","master_left_bits","master_right_bits","record_left_bits","record_right_bits"},{}) ||
       !fields("keyboard0",{"aux_model"},{"allow_output_reset","aux_enabled"}) ||
       !fields("sb0",{"subtype","ess_type","reveal_sc_type","io_alias"},{}) ||
       !fields("opl0",{},{"pcm_boost_enable"}) || !fields("midi0",{},{"roland_gs_sysex"}) ||
       !fields("speaker0",{},{}) || !fields("mpu0",{},{}))return false;
    // Explicit remaining native configuration schemas (schema1 description).
    if(!fields("memory0",{"address_bits","alias_page_mask","backing_pages","reported_pages"},{"a20_fake_changeable","a20_fast_changeable","a20_guest_changeable"},{}) ||
       !fields("dos0",{"version_major","version_minor","version_revision","hma_initial_free"},{"lfn","host_clock_sync","kernel_in_hma","umb_allocation","jdosv","kdosv","pdosv","tdosv","j3100","freed_mcb_resize","repair_psp_mcb","zero_allocation","console_int16"},{"mscdex_device_name"}) ||
       !fields("vga0",{"vram_bytes","vbe_window_bytes","vbe_granularity_bytes","memory_io_delay_ns"},{"vbe_window_literal","inactive_ram_fill","memory_io_optimization","linear_framebuffer_delay","ignore_oddeven","ignore_extended_memory_bit","horizontal_retrace_effects","supermegazeux_256color_text","horizontal_panning_effects","sierra_ramdac","ega_per_scanline_panning","resize_delay","ignore_smaller_hdisplay","ignore_vblank_wraparound","double_buffered_line_compare"},{"architecture","extension"}) ||
       !fields("int10_0",{"vbe_window_size","vbe_window_granularity","rom_font_8_first","rom_font_8_second","rom_font_13","rom_font_14","rom_font_16","rom_font_14_alternate","rom_font_16_alternate","rom_font_19","rom_static_state","rom_video_save_pointers","rom_video_dynamic_save_area","rom_video_parameter_table","rom_video_save_pointer_table","rom_video_dcc_table","rom_oemstring","rom_vesa_modes","rom_wait_retrace","rom_set_window","rom_pmode_interface","rom_pmode_interface_size","rom_pmode_interface_start","rom_pmode_interface_window","rom_pmode_interface_palette","rom_vesa_alloc_modes","rom_used"},{"vesa_nolfb","vesa_oldvbe","vesa_oldvbe10","vesa_vbe3","vbe_window_size_literal"},{}) ||
       !fields("rtc0",{},{"host_clock_sync"},{}) ||
       !fields("pit0",{"clock_hz"},{"speaker_clock_lock"},{}) ||
       !fields("io0",{"delay_ns_8","delay_ns_16","delay_ns_32"},{},{}) ||
       !fields("gameport0",{"joystick_type"},{"timed_route"},{}) ||
       !fields("fpu0",{"architecture"},{},{}) ||
       !fields("clipboard0",{"access"},{"secure_mode"},{"device_name"}) ||
       !fields("host_adapter0",{},{},{}) ||
       !fields("renderer0",{},{},{}) ||
       !fields("ems0",{},{"zero_int67"},{}) ||
       !fields("xms0",{},{},{}) ||
       !fields("serialports",{},{},{}) ||
       !fields("parallelports",{},{},{}) ||
       !fields("pic0",{"irq_delay_ns","irq_hack_0","irq_hack_1","irq_hack_2","irq_hack_3","irq_hack_4","irq_hack_5","irq_hack_6","irq_hack_7","irq_hack_8","irq_hack_9","irq_hack_10","irq_hack_11","irq_hack_12","irq_hack_13","irq_hack_14","irq_hack_15"},{"ignore_cascade_in_service","never_mark_cascade_in_service","slave_enabled","xt_nmi_mask"},{}))return false;
    // Optional models remain closed typed schemas too. This does not enable
    // their external output/font resources or qualify runtime payloads.
    for(const auto &owner:machine.owners) {
        if(owner.model=="dosbox-x.16550-dummy" &&
           !fields(owner.instance.c_str(),{"port_index","io_base","irq"},{},{}))return false;
        if(owner.model=="dosbox-x.parallel.printer-redirection" &&
           !fields(owner.instance.c_str(),{"index","base","irq"},{},{}))return false;
        if(owner.model=="dosbox-x.parallel.file" &&
           !fields(owner.instance.c_str(),{"index","base","irq","output_mode","timeout_ms","translation_codepage"},
                {"shell_hide","append_form_feed","append_line_feed"},
                {"output_name","action_ps","action_pcl","action_default","action_error"}))return false;
        if((owner.model=="dosbox-x.printer-service" || owner.model=="dosbox-x.dormant-printer-service") &&
           !fields(owner.instance.c_str(),{"dpi","width_tenths_inch","height_tenths_inch","timeout_ms"},
                {"multipage","shell_hide"},{"engine_schema","output_job_schema","current_font_schema",
                "future_font_schema","dbcs_mode","output_method","document_path","font_path","device",
                "action_default","action_error"}))return false;
    }
    if(seen.count("voodoo0") && !fields("voodoo0",{},{},{}))return false;
    // Independently prescribed core profile, not equality with a second copy of
    // the same unsupported config. Other owner policies still require their
    // explicit qualification; this gate must not advertise complete readiness.
    auto number=[&](const char *instance,const char *name,
                    FileMachineValue::Type type,uint64_t expected) {
        unsigned matches=0;
        for(const auto &owner:machine.owners)if(owner.instance==instance)
            for(const auto &v:owner.configuration)if(v.name==name) {
                if(v.type!=type || v.number!=expected || !v.text.empty())return false;
                ++matches;
            }
        return matches==1;
    };
    const auto u=FileMachineValue::Type::unsigned_integer;
    const auto b=FileMachineValue::Type::boolean;
    // CPU_ARCHTYPE_MIXED is stable native value 0xfe; normal-core identity is
    // already represented by the required model, never guessed from a label.
    if(!number("cpu0","architecture",u,0xfe) ||
       !number("cpu0","cycles",u,3000) || !number("cpu0","fpu_dispatch",b,1) ||
       !number("memory0","backing_pages",u,4096) ||
       !number("memory0","reported_pages",u,4096) ||
       !number("mixer0","rate",u,44100) || !number("mixer0","mute",u,1) ||
       !number("rtc0","host_clock_sync",b,0) ||
       !number("dos0","host_clock_sync",b,0))return false;
    // Model membership alone cannot distinguish EGA from the chosen VGA
    // architecture. Do not admit two equally unsupported native endpoints.
    unsigned architectures=0;
    for(const auto &owner:machine.owners)if(owner.instance=="vga0")
        for(const auto &value:owner.configuration)if(value.name=="architecture") {
            if(value.type!=FileMachineValue::Type::text || value.number || value.text!="vga")return false;
            ++architectures;
        }
    if(architectures!=1)return false;
    // DMA exposes native bool policies as unsigned wire values and a shifted
    // tri-state (-1/0/1 -> 0/1/2), not arbitrary integers. Two controllers are
    // mandatory for the selected AT pair. Validate independently of endpoint
    // equality, retaining alternate *valid* policies for canonical comparison.
    for(const auto &owner:machine.owners)if(owner.instance=="dma0")
        for(const auto &value:owner.configuration) {
            if(value.name=="isa_dma_128k_policy") {
                if(value.number>2)return false;
            } else if(value.name=="primary_enabled" || value.name=="secondary_enabled") {
                if(value.number!=1)return false;
            } else if(value.number>1)return false;
        }
    // These fields encode explicitly 32-bit native bit patterns, not arbitrary
    // uint64 integers. Preserve all bit patterns (including signed mouse policy
    // encodings); reject high bits rather than truncating during reconstruction.
    for(const auto &owner:machine.owners)
        for(const auto &value:owner.configuration) {
            const bool mouse_bits=owner.instance=="mouse0" &&
                (value.name=="adjust_x_i32_bits" || value.name=="adjust_y_i32_bits" ||
                 value.name=="mickey_threshold_i32_bits");
            const bool gain_bits=owner.instance=="mixer0" &&
                (value.name=="master_left_bits" || value.name=="master_right_bits" ||
                 value.name=="record_left_bits" || value.name=="record_right_bits");
            if((mouse_bits || gain_bits) && value.number>UINT32_MAX)return false;
        }
    // CP06 and MMJ1 are closed composed logical inventories. Reject invented,
    // omitted or duplicate nested paths even if both native endpoints happen
    // to describe the same unsupported layout. Only these native installers
    // may own their state; witnesses in other records do not install RAM/CPU.
    auto composed=[&](const char *owner,const char *record,uint32_t schema,
                      std::initializer_list<const char *> paths) {
        std::map<std::string,bool> expected;
        expected.emplace("",false);
        for(const char *path:paths)expected.emplace(path,false);
        for(const auto &binding:machine.bindings) {
            if(binding.record!=record) {
                if(binding.installer==owner && binding.owner!=owner)return false;
                continue;
            }
            const auto slot=expected.find(binding.path);
            if(slot==expected.end() || slot->second || binding.owner!=owner ||
               binding.installer!=owner || binding.schema!=schema)return false;
            slot->second=true;
        }
        for(const auto &slot:expected)if(!slot.second)return false;
        return true;
    };
    if(!composed("cpu0","CPU",6,{"control","registers","flags","gdt","tss","paging"}) ||
       !composed("memory0","Memory",1,{"ram","a20","allocator","handlers","lfb","routing"}) ||
       !composed("dos0","Dos",8,{"nested","globals","virtual_inventory","device_registry","multiplex",
          "nested.strategy","nested.tables","nested.mscdex","nested.console","nested.searches",
          "nested.files","nested.drives","nested.patterns","nested.routing","nested.lfn_bindings",
          "nested.memory_geometry","nested.table_pointers","nested.country","nested.callstate"}) ||
       !composed("xms0","XMS",1,{}) || !composed("ems0","EMS",5,{}))return false;
    // Composed records with distinct child owners still have one installer.
    // List schema slots explicitly rather than accepting arbitrary nested paths.
    auto aggregate=[&](const char *record,const char *installer,uint32_t schema,
                       std::initializer_list<std::pair<const char *,const char *>> slots) {
        std::map<std::string,std::string> expected;
        for(const auto &slot:slots)expected.emplace(slot.first,slot.second);
        for(const auto &binding:machine.bindings)if(binding.record==record) {
            const auto slot=expected.find(binding.path);
            if(slot==expected.end() || binding.owner!=slot->second ||
               binding.installer!=installer || binding.schema!=schema)return false;
            expected.erase(slot);
        }
        return expected.empty();
    };
    if(!aggregate("Mixer","mixer0",1,{{"","mixer0"},{"global","mixer0"},
            {"opl","opl0"},{"mpu401","mpu0"},{"speaker","speaker0"},{"sblaster","sb0"}}) ||
       !aggregate("Vga","vga0",2,{{"","vga0"},{"crtc","vga0"},{"dac","vga0"},
            {"backing","vga0"},{"draw","vga0"},{"draw.frame","vga0"},
            {"draw.feedback","vga0"},{"draw.producer","vga0"},{"draw.bundle","vga0"},
            {"renderer.palette","renderer0"},{"renderer.frame","renderer0"},
            {"renderer.phase","renderer0"},{"renderer.mode","renderer0"},
            {"renderer.dispatch","renderer0"},{"renderer.raster","renderer0"},
            {"renderer.raster.source","renderer0"},{"renderer.raster.lines","renderer0"},
            {"renderer.raster.progress","renderer0"}}) ||
       !aggregate("Render","vga0",1,{{"","renderer0"}}))return false;
    struct Leaf {const char *owner,*record;uint32_t schema;};
    static const Leaf leaves[]={
        {"clipboard0","ClipboardDevice",2},{"fpu0","FPU",2},{"midi0","Midi",1},
        {"dma0","DMA",2},{"rtc0","CMOS",2},{"io0","IO handler",2},
        {"gameport0","Joystick",1},{"keyboard0","Keyboard",2},{"pit0","IntTimer10",1},
        {"pic0","Pic",3},{"mouse0","Mouse",1},{"int10_0","Int10",3},
        {"host_adapter0","Dosbox-x",1}
    };
    for(const auto &leaf:leaves)if(!composed(leaf.owner,leaf.record,leaf.schema,{}))return false;
    // Optional native ports contribute one logical child, not new top-level
    // archive records or independent installers. Enumerate expected slots from
    // the already-closed instance catalogue, never from incoming bindings.
    for(const char *record:{"SerialPorts","ParallelPorts"}) {
        const bool serial=std::string(record)=="SerialPorts";
        const std::string installer=serial?"serialports":"parallelports";
        std::map<std::string,std::string> slots;slots.emplace("",installer);
        for(unsigned i=0;i<9;++i) {
            const std::string instance=serial?"uart"+std::to_string(i):"lpt"+std::to_string(i+1);
            if(seen.count(instance))slots.emplace("port"+std::to_string(i),instance);
        }
        if(!serial && seen.count("printer0"))slots.emplace("printer-service","printer0");
        for(const auto &binding:machine.bindings)if(binding.record==record) {
            const auto slot=slots.find(binding.path);
            if(slot==slots.end() || binding.owner!=slot->second || binding.installer!=installer ||
               binding.schema!=(serial?1u:3u))return false;
            slots.erase(slot);
        }
        if(!slots.empty())return false;
    }
    if(seen.count("voodoo0") && !composed("voodoo0","Voodoo",1,{}))return false;
    // No extra top-level records, including a second independent nested owner.
    for(const auto &binding:machine.bindings) {
        bool known=false;
        for(const auto &leaf:leaves)if(binding.record==leaf.record)known=true;
        for(const char *record:{"CPU","Memory","Dos","XMS","EMS","Mixer","Vga","Render",
                                "SerialPorts","ParallelPorts","Voodoo"})if(binding.record==record)known=true;
        if(!known)return false;
    }
    // Selected sound/DMA/input hardware routes. Explicit expected ranges may
    // overlap (SB/OPL aliases); do not invent a global no-overlap requirement.
    struct Route {const char *owner,*kind;uint64_t start,length;};
    static const Route routes[]={
        {"sb0","port",0x220,16},{"sb0","irq",7,1},{"sb0","dma",1,1},{"sb0","dma",5,1},
        {"opl0","port",0x388,4},{"opl0","port",0x220,4},{"opl0","port",0x228,2},
        {"mpu0","port",0x330,2},{"mpu0","irq",9,1},
        {"keyboard0","port",0x60,2},{"keyboard0","port",0x64,1},
        {"dma0","port",0,16},{"dma0","port",0x80,16}
    };
    for(const char *id:{"sb0","opl0","mpu0","keyboard0","dma0"}) {
        std::map<std::pair<std::string,uint64_t>,uint64_t> expected;
        for(const auto &r:routes)if(std::string(r.owner)==id)expected.emplace(std::make_pair(r.kind,r.start),r.length);
        if(std::string(id)=="dma0")for(unsigned port=0xc0;port<=0xde;port+=2)
            expected.emplace(std::make_pair("port",port),1);
        for(const auto &r:machine.resources)if(r.owner==id) {
            const auto slot=expected.find(std::make_pair(r.kind,r.start));
            if(slot==expected.end() || slot->second!=r.length)return false;
            expected.erase(slot);
        }
        if(!expected.empty())return false;
    }
    struct Connection {const char *source,*connection,*target;};
    static const Connection connections[]={
        {"sb0","output","mixer0"},{"sb0","dma","dma0"},{"sb0","interrupt","pic0"},
        {"opl0","output","mixer0"},{"mpu0","sink","midi0"},{"mpu0","interrupt","pic0"},
        {"speaker0","output","mixer0"},{"speaker0","timer","pit0"},
        {"mixer0","clock","pic0"},{"dma0","memory","memory0"},
        {"fpu0","processor","cpu0"},{"io0","processor","cpu0"},
        {"clipboard0","dos-device-registry","dos0"},{"dos0","memory","memory0"},
        {"mouse0","dos","dos0"},{"mouse0","clock","pic0"},
        {"int10_0","memory","memory0"},{"int10_0","video","vga0"},
        {"xms0","dos","dos0"},{"xms0","memory","memory0"},
        {"ems0","dos","dos0"},{"ems0","memory","memory0"},
        {"vga0","memory","memory0"},{"vga0","bios","int10_0"},
        {"renderer0","video","vga0"}
    };
    for(const char *id:{"sb0","opl0","mpu0","speaker0","mixer0","dma0",
                        "fpu0","io0","clipboard0","mouse0","int10_0","xms0","ems0",
                        "vga0","renderer0","cpu0","memory0","midi0","host_adapter0","gameport0"}) {
        std::map<std::string,std::string> expected;
        for(const auto &c:connections)if(std::string(c.source)==id)expected.emplace(c.connection,c.target);
        for(const auto &c:machine.links)if(c.source==id) {
            const auto slot=expected.find(c.connection);
            if(slot==expected.end() || slot->second!=c.target)return false;
            expected.erase(slot);
        }
        if(!expected.empty())return false;
    }
    // These owners describe no independent guest address-space resource.
    // Host reconstruction handles are not archived machine resources.
    for(const auto &r:machine.resources)for(const char *id:{"cpu0","fpu0","io0","clipboard0",
        "dos0","mouse0","int10_0","xms0","ems0","renderer0","memory0","midi0",
        "host_adapter0","speaker0","mixer0"})if(r.owner==id)return false;
    unsigned gameports=0;
    for(const auto &r:machine.resources)if(r.owner=="gameport0") {
        if(r.kind!="port" || r.start!=0x201 || r.length!=1)return false;
        ++gameports;
    }
    if(gameports!=1)return false;
    // BIOS PS/2 auxiliary routing follows a typed actual owner policy; it is
    // not guessed from host mouse availability or from the incoming link list.
    bool aux=false;unsigned aux_fields=0;
    for(const auto &o:machine.owners)if(o.instance=="keyboard0")for(const auto &v:o.configuration)
        if(v.name=="aux_enabled") {
            if(v.type!=b || v.number>1 || !v.text.empty())return false;
            aux=v.number!=0;++aux_fields;
        }
    if(aux_fields!=1)return false;
    bool irq1=false,irq12=false;
    for(const auto &c:machine.links)if(c.source=="keyboard0") {
        if(c.target!="pic0")return false;
        if(c.connection=="irq1" && !irq1)irq1=true;
        else if(c.connection=="irq12" && aux && !irq12)irq12=true;
        else return false;
    }
    if(!irq1 || irq12!=aux)return false;
    // Compose optional existing port topology from typed native configuration,
    // never from resource/link lists that could agree on an unsupported shape.
    // This is bounded structural admission, not peripheral runtime support.
    std::map<std::string,std::string> serial_links,parallel_links;
    std::string first_lpt;
    bool printer_used=false;
    for(unsigned i=0;i<9;++i)for(bool serial:{true,false}) {
        const std::string id=serial?"uart"+std::to_string(i):"lpt"+std::to_string(i+1);
        if(!seen.count(id))continue;
        uint64_t base=0,irq=0;
        auto field=[&](const char *name,uint64_t &out) {
            unsigned count=0;
            for(const auto &o:machine.owners)if(o.instance==id)for(const auto &v:o.configuration)
                if(v.name==name) {
                    if(v.type!=u || !v.text.empty())return false;
                    out=v.number;++count;
                }
            return count==1;
        };
        uint64_t index=0;
        if(!field(serial?"port_index":"index",index) || index!=i ||
           !field(serial?"io_base":"base",base) || !field("irq",irq) ||
           base>65536u-(serial?8u:3u) || irq>15)return false;
        bool port_seen=false,irq_seen=false;
        for(const auto &r:machine.resources)if(r.owner==id) {
            if(r.kind=="port" && !port_seen && r.start==base && r.length==(serial?8u:3u))port_seen=true;
            else if(r.kind=="irq" && !irq_seen && r.start==irq && r.length==1)irq_seen=true;
            else return false;
        }
        if(!port_seen || !irq_seen)return false;
        (serial?serial_links:parallel_links).emplace("port"+std::to_string(i),id);
        bool redirection=false;
        for(const auto &o:machine.owners)if(o.instance==id)
            redirection=o.model=="dosbox-x.parallel.printer-redirection";
        if(redirection) {printer_used=true;}
        if(!serial && first_lpt.empty())first_lpt=id;
        unsigned links=0;
        for(const auto &c:machine.links)if(c.source==id) {
            if(!redirection || c.connection!="printer-service" || c.target!="printer0")return false;
            ++links;
        }
        if(links!=(redirection?1u:0u))return false;
    }
    if(printer_used!=bool(seen.count("printer0")))return false;
    for(const char *id:{"serialports","parallelports","dos0","printer0"}) {
        auto expected=std::string(id)=="serialports"?serial_links:
            std::string(id)=="parallelports"?parallel_links:std::map<std::string,std::string>{};
        if(std::string(id)=="dos0") {
            expected.emplace("memory","memory0");
            if(!first_lpt.empty())expected.emplace("prn-forward-target",first_lpt);
        }
        for(const auto &c:machine.links)if(c.source==id) {
            const auto slot=expected.find(c.connection);
            if(slot==expected.end() || slot->second!=c.target)return false;
            expected.erase(slot);
        }
        if(!expected.empty())return false;
    }
    for(const auto &r:machine.resources)if(r.owner=="serialports" ||
        r.owner=="parallelports" || r.owner=="printer0" || r.owner=="vga0")return false;
    // Fixed AT interrupt/timer/RTC port topology. This is a prescription,
    // not a collision policy or an attempt to reconstruct host I/O resources.
    for(const char *id:{"pic0","pit0","rtc0"}) {
        std::map<uint64_t,uint64_t> ports;
        if(std::string(id)=="pic0") {ports.emplace(0x20,2);ports.emplace(0xa0,2);}
        if(std::string(id)=="pit0")ports.emplace(0x40,4);
        if(std::string(id)=="rtc0")ports.emplace(0x70,2);
        for(const auto &resource:machine.resources)if(resource.owner==id) {
            const auto port=ports.find(resource.start);
            if(resource.kind!="port" || port==ports.end() || port->second!=resource.length)return false;
            ports.erase(port);
        }
        if(!ports.empty())return false;
    }
    for(const char *id:{"pit0","rtc0"}) {
        unsigned count=0;
        for(const auto &link:machine.links)if(link.source==id) {
            if(link.target!="pic0" || link.connection!=(std::string(id)=="pit0"?"irq0":"irq8"))return false;
            ++count;
        }
        if(count!=1)return false;
    }
    return true;
}

bool SaveState::describeFileMachine(FileMachineDescription &out,
                                   const std::string &profile,
                                   std::string *rejected_component) const
{
    if(!fileMachineProfileKnown(profile))return false;
    if(duplicate_component_identity || components.empty())return false;
    FileMachineDescription value;
    value.schema=1;value.profile=profile;
    const size_t count=components.size();
    for(const auto &entry:components) {
        // Report the first actual supplement that cannot compose, without
        // exposing a partial inventory or inferring missing device models.
        if(!entry.second.comp.describeFileMachine(value)) {
            if(rejected_component)*rejected_component=entry.first;
            return false;
        }
        if(duplicate_component_identity || components.size()!=count ||
           value.schema!=1 || value.profile!=profile ||
           value.owners.size()>1024 || value.bindings.size()>1024 ||
           value.links.size()>1024 || value.resources.size()>1024)return false;
    }
    for(auto &owner:value.owners) {
        if(owner.configuration.size()>128)return false;
        std::sort(owner.configuration.begin(),owner.configuration.end(),
            [](const FileMachineValue &a,const FileMachineValue &b){return a.name<b.name;});
        std::string previous;
        for(const auto &config:owner.configuration) {
            if(!machineIdentifier(config.name) || config.name==previous)return false;
            previous=config.name;
            switch(config.type) {
            case FileMachineValue::Type::boolean:
                if(config.number>1 || !config.text.empty())return false;
                break;
            case FileMachineValue::Type::unsigned_integer:
                if(!config.text.empty())return false;
                break;
            case FileMachineValue::Type::text:
                if(config.number || !manifestText(config.text))return false;
                break;
            default:return false;
            }
        }
    }
    auto named=[](const FileMachineOwner &a,const FileMachineOwner &b){return a.instance<b.instance;};
    std::sort(value.owners.begin(),value.owners.end(),named);
    for(size_t i=0;i<value.owners.size();++i)
        if(!machineIdentifier(value.owners[i].instance) ||
           !machineIdentifier(value.owners[i].model) || !value.owners[i].model_schema ||
           (i && value.owners[i-1].instance==value.owners[i].instance))return false;
    for(const auto &entry:components) {
        bool bound=false;
        for(const auto &binding:value.bindings)if(binding.record==entry.first)bound=true;
        if(!bound)return false;
    }
    auto has_owner=[&](const std::string &id) {
        for(const auto &owner:value.owners)if(owner.instance==id)return true;
        return false;
    };
    std::map<std::string,bool> bound_owners;
    std::map<std::string,bool> logical_paths;
    for(const auto &binding:value.bindings) {
        const auto record=components.find(binding.record);
        if((!binding.path.empty() && !machineIdentifier(binding.path)) ||
           !has_owner(binding.owner) || !has_owner(binding.installer) ||
           record==components.end() || !binding.schema ||
           record->second.comp.fileSchema()!=binding.schema ||
           !logical_paths.emplace(binding.owner+"\n"+binding.path,true).second)return false;
        bound_owners[binding.owner]=true;
    }
    if(bound_owners.size()!=value.owners.size())return false;
    for(const auto &link:value.links)
        if(!has_owner(link.source) || !has_owner(link.target) || !machineIdentifier(link.connection))return false;
    for(const auto &resource:value.resources) {
        if(!has_owner(resource.owner) || !resource.length ||
           resource.start>UINT64_MAX-resource.length)return false;
        bool hardware=false;
        for(const auto &owner:value.owners)if(owner.instance==resource.owner)hardware=owner.hardware;
        if(!hardware)return false;
    }
    auto binding_order=[](const FileMachineBinding &a,const FileMachineBinding &b) {
        if(a.owner!=b.owner)return a.owner<b.owner;
        if(a.record!=b.record)return a.record<b.record;
        return a.path<b.path;
    };
    std::sort(value.bindings.begin(),value.bindings.end(),binding_order);
    std::sort(value.links.begin(),value.links.end(),[](const FileMachineDescription::Link &a,const FileMachineDescription::Link &b){
        if(a.source!=b.source)return a.source<b.source;
        if(a.connection!=b.connection)return a.connection<b.connection;
        return a.target<b.target;
    });
    std::sort(value.resources.begin(),value.resources.end(),[](const FileMachineResource &a,const FileMachineResource &b){
        if(a.owner!=b.owner)return a.owner<b.owner;
        if(a.kind!=b.kind)return a.kind<b.kind;
        return a.start<b.start;
    });
    // Composition must reject the same ambiguous topology that the later
    // manifest encoder rejects, before any external inventory scan starts.
    for(size_t i=0;i<value.links.size();++i) {
        const auto &link=value.links[i];
        if(i && value.links[i-1].source==link.source &&
           value.links[i-1].connection==link.connection && value.links[i-1].target==link.target)return false;
    }
    for(size_t i=0;i<value.resources.size();++i) {
        const auto &resource=value.resources[i];
        if(resource.kind!="port" && resource.kind!="memory" &&
           resource.kind!="irq" && resource.kind!="dma")return false;
        if(i) {
            const auto &prior=value.resources[i-1];
            if(prior.owner==resource.owner && prior.kind==resource.kind &&
               resource.start<prior.start+prior.length)return false;
        }
    }
    // Structural encoding and semantic selected-profile admission remain separate.
    // No partial inventory escapes when any enabled owner lacks this capability.
    out=std::move(value);return true;
}

bool SaveState::fileManifest(const FileManifestIdentity &id, const Checkpoint &parts,
                             std::string &out) const
{
    return encodeFileManifest(id,parts,out,true);
}

bool SaveState::resolvedFileManifest(const FileManifestIdentity &id, const Checkpoint &parts,
                                     std::string &out) const
{
    // A source archive describes the actual enabled owners, not caller-authored
    // model/configuration labels. Apply the same structural admission as the
    // destination before certifying any captured payloads.
    if(id.machine.schema!=1 || !fileMachineProfileKnown(id.machine.profile) ||
       (id.machine.profile=="exec-real-ro.bootstrap1" && !bootstrapFileDependencies(id)))return false;
    FileManifestIdentity actual=id;
    if(!describeFileMachine(actual.machine,id.machine.profile) ||
       (id.machine.profile=="exec-real-ro.bootstrap1" &&
        (!bootstrapFileMachineCatalogue(actual.machine) || !bootstrapFileDependencies(actual))))return false;
    std::string proposed,resolved;
    if(!encodeFileManifest(id,parts,proposed,false) ||
       !encodeFileManifest(actual,parts,resolved,false) || proposed!=resolved)return false;
    std::string validated;
    if(!encodeFileManifest(actual,parts,validated,true) || validated!=resolved)return false;
    // Qualification callbacks must not let a stale configuration escape.
    if(!describeFileMachine(actual.machine,id.machine.profile) ||
       (id.machine.profile=="exec-real-ro.bootstrap1" &&
        (!bootstrapFileMachineCatalogue(actual.machine) || !bootstrapFileDependencies(actual))) ||
       !encodeFileManifest(actual,parts,proposed,false) || proposed!=validated)return false;
    out.swap(validated);return true;
}

bool SaveState::preflightFileManifest(const std::string &manifest,
        const FileManifestIdentity &resolved, const Checkpoint &parts) const
{
    // Compare bounded canonical structure against the actual destination owner
    // inventory BEFORE asking owners to interpret any incoming logical bytes.
    // This admits only this resolved instance catalogue, not arbitrary factories.
    // Candidate exec-real-ro.1 is not an alias for the adopted lean profile.
    // This intermediate has no candidate-profile admission or v1 migration.
    if(manifest.size()>65536 || resolved.machine.schema!=1 ||
       !fileMachineProfileKnown(resolved.machine.profile))return false;
    // Only launch/profile selection and external receipts come from the caller.
    // Owner supplements are native destination facts, recomposed below. Applying
    // owner-based dependency refusal to a stale caller inventory contradicts
    // that contract and can reject a valid fresh destination before sampling it.
    FileManifestIdentity expected=resolved;
    if(!describeFileMachine(expected.machine,resolved.machine.profile) ||
       (resolved.machine.profile=="exec-real-ro.bootstrap1" &&
        (!bootstrapFileMachineCatalogue(expected.machine) || !bootstrapFileDependencies(expected))))return false;
    std::string canonical;
    if(!encodeFileManifest(expected,parts,canonical,false) || manifest!=canonical)return false;
    std::string records;
    if(!registeredFileComponentRecords(parts,records) ||
       !describeFileMachine(expected.machine,resolved.machine.profile) ||
       (resolved.machine.profile=="exec-real-ro.bootstrap1" &&
        (!bootstrapFileMachineCatalogue(expected.machine) || !bootstrapFileDependencies(expected))))return false;
    // Validators may discover a changed schema or native inventory. Recheck
    // the exact structural admission; never stamp a stale description.
    return encodeFileManifest(expected,parts,canonical,false) && manifest==canonical;
}

// Compatibility adapter for strict owners with no retained resource stage yet.
// Own immutable bytes so callers cannot invalidate a borrowed span at commit.
// This is deliberately NOT a claim of complete native resource preparation.
std::unique_ptr<SaveState::FileInstallStage>
SaveState::Component::prepareFileInstall(const std::string &bytes) {
    struct Stage final : FileInstallStage {
        Component &owner;std::string bytes;bool used=false;
        Stage(Component &owner_,const std::string &bytes_):owner(owner_),bytes(bytes_){}
        bool commit() override {
            if(used)return false;used=true;
            return owner.installFileBytes(bytes);
        }
    };
    if(!validateFileBytes(bytes))return {};
    return std::unique_ptr<FileInstallStage>(new Stage(*this,bytes));
}

// Explicit dependency order for the first selected machine. Never legacy
// checkpointLoad/alphabetic dispatch. Memory alone installs RAM/mappings; Dos
// validates captured overlap and installs only DOS objects. Render is an
// effect-free binding, while Vga performs joined backend/palette/dispatch last.
bool SaveState::installFileManifest(const std::string &manifest,
        const FileManifestIdentity &resolved,const Checkpoint &parts,
        const std::function<bool()> &check) {
    static const char *const order[]={
        "Memory","Dos","XMS","EMS","CPU","FPU","IO handler",
        "CMOS","DMA","IntTimer10","Mixer","Keyboard","Mouse",
        "Joystick","Midi","SerialPorts","ParallelPorts","ClipboardDevice",
        "Dosbox-x","Int10","Pic","Render","Vga","Voodoo"
    };
    // Pin actual component objects before ANY installer effects. All admission
    // and allocation failures here remain pre-effect refusals.
    std::vector<std::unique_ptr<FileInstallStage>> plan;
    try {
        if(!check || !check() || resolved.machine.profile!="exec-real-ro.bootstrap1" ||
           !preflightFileManifest(manifest,resolved,parts) || !check())return false;
        if(components.size()!=sizeof(order)/sizeof(*order) && components.size()+1!=sizeof(order)/sizeof(*order))return false;
        plan.reserve(components.size());
        for(const char *name:order) {
            if(std::string(name)=="Voodoo" && !components.count(name))continue;
            auto component=components.find(name);auto payload=parts.find(name);
            if(component==components.end() || payload==parts.end())return false;
            auto stage=component->second.comp.prepareFileInstall(payload->second);
            if(!stage || !check())return false;
            plan.push_back(std::move(stage));
        }
        if(!check())return false;
    } catch(...) {return false;}
    // From the first call onward even a false/throw/late-cancel may follow
    // partial mutation. No rollback, retry, or successful stale-E return.
    bool entered_installer=false;
    try {
        for(const auto &step:plan) {
            if(!check()) {
                if(!entered_installer)return false;
                throw FileInstallFatal{};
            }
            // The first commit may mutate before returning false/throwing.
            entered_installer=true;
            if(!step->commit())throw FileInstallFatal{};
        }
        if(!check())throw FileInstallFatal{};
    } catch(...) {if(!entered_installer)return false;throw FileInstallFatal{};}
    return true;
}

bool SaveState::encodeFileManifest(const FileManifestIdentity &id, const Checkpoint &parts,
                                  std::string &out, bool validate_payloads) const
{
    if(id.build_sha256.size()!=32 || (id.pointer_width!=4 && id.pointer_width!=8) ||
       id.endian>1 || id.drives.empty() || id.drives.size()>8 ||
       id.program_sha256.size()!=32 || id.program.size()<4 || id.program[1]!=':' ||
       (id.program[2]!='/' && id.program[2]!='\\') || !manifestText(id.program))return false;
    std::string resolved_program;
    if(!resolveFileManifestProgram(id.program,id.drives,resolved_program) ||
       resolved_program!=id.program_sha256)return false;
    std::string records;
    std::string bytes="DYLS";
    auto word=[&](uint32_t v){for(unsigned i=0;i<4;++i)bytes.push_back(char((v>>(8*i))&255));};
    auto text=[&](const std::string &v){
        if(v.size()>65536 || bytes.size()+4+v.size()>65536)return false;
        word(static_cast<uint32_t>(v.size()));bytes+=v;return true;
    };
    auto flag=[&](bool v){bytes.push_back(v?1:0);};
    word(2);bytes+=id.build_sha256;bytes.push_back(id.pointer_width);bytes.push_back(id.endian);
    const auto &machine=id.machine;

    auto wide=[&](uint64_t n){for(unsigned j=0;j<8;++j)bytes.push_back(char(n>>(8*j)));};
    if(machine.schema!=1 || !machineIdentifier(machine.profile) || machine.owners.empty() ||
       machine.owners.size()>1024 || machine.links.size()>1024 ||
       machine.resources.size()>1024 || machine.bindings.size()>1024)return false;
    word(machine.schema);if(!text(machine.profile))return false;
    std::map<std::string,bool> owners;
    std::string previous_id;
    word(uint32_t(machine.owners.size()));
    for(const auto &item:machine.owners) {
        if(!machineIdentifier(item.instance) || item.instance<=previous_id ||
           !machineIdentifier(item.model) || !item.model_schema || item.configuration.size()>128)return false;
        previous_id=item.instance;owners.emplace(item.instance,item.hardware);
        if(!text(item.instance) || !text(item.model))return false;
        word(item.model_schema);flag(item.hardware);word(uint32_t(item.configuration.size()));
        std::string last;
        for(const auto &value:item.configuration) {
            if(!machineIdentifier(value.name) || value.name<=last || !text(value.name))return false;
            last=value.name;bytes.push_back(char(value.type));
            switch(value.type) {
            case FileMachineValue::Type::boolean:
                if(value.number>1 || !value.text.empty())return false;
                flag(value.number!=0);break;
            case FileMachineValue::Type::unsigned_integer:
                if(!value.text.empty())return false;
                wide(value.number);break;
            case FileMachineValue::Type::text:
                if(value.number || !manifestText(value.text) || !text(value.text))return false;
                break;
            default:return false;
            }
        }
    }
    // Canonical strict order prevents ambiguous duplicate edges/resources/bindings.
    std::string last_key;
    word(uint32_t(machine.links.size()));
    for(const auto &link:machine.links) {
        const std::string key=link.source+"\n"+link.connection+"\n"+link.target;
        if(!owners.count(link.source) || !owners.count(link.target) ||
           !machineIdentifier(link.connection) || key<=last_key)return false;
        last_key=key;
        if(!text(link.source) || !text(link.connection) || !text(link.target))return false;
    }
    last_key.clear();word(uint32_t(machine.resources.size()));
    for(const auto &resource:machine.resources) {
        const auto owner=owners.find(resource.owner);
        const std::string key=resource.owner+"\n"+resource.kind;
        if(owner==owners.end() || !owner->second ||
           (resource.kind!="port" && resource.kind!="memory" && resource.kind!="irq" && resource.kind!="dma") ||
           !resource.length || resource.start>UINT64_MAX-resource.length || key<last_key)return false;
        // Same owner/kind may have several disjoint ranges; exact duplicates and
        // overlap are refused below. Shared IRQs between owners are representable.
        for(const auto &prior:machine.resources) {
            if(&prior==&resource)break;
            if(prior.owner==resource.owner && prior.kind==resource.kind &&
               resource.start<prior.start+prior.length && prior.start<resource.start+resource.length)return false;
        }
        last_key=key;
        if(!text(resource.owner) || !text(resource.kind))return false;
        wide(resource.start);wide(resource.length);
    }
    std::map<std::string,bool> covered,records_covered;
    std::map<std::string,std::string> installers;
    last_key.clear();word(uint32_t(machine.bindings.size()));
    for(const auto &binding:machine.bindings) {
        const std::string key=binding.owner+"\n"+binding.record+"\n"+binding.path;
        const auto record=parts.find(binding.record);
        const auto native=components.find(binding.record);
        if(!owners.count(binding.owner) || !owners.count(binding.installer) ||
           record==parts.end() || native==components.end() || !binding.schema ||
           binding.schema!=native->second.comp.fileSchema() ||
           (!binding.path.empty() && !machineIdentifier(binding.path)) || key<=last_key)return false;
        // A composed owner can have disjoint paths, but one logical path has one installer.
        const std::string logical=binding.owner+"\n"+binding.path;
        if(!installers.emplace(logical,binding.installer).second)return false;
        last_key=key;covered[binding.owner]=true;records_covered[binding.record]=true;
        if(!text(binding.owner) || !text(binding.record) || !text(binding.path) || !text(binding.installer))return false;
        word(binding.schema);
    }
    if(covered.size()!=owners.size() || records_covered.size()!=parts.size())return false;
    // Establish the complete structural description and bindings before owner
    // callbacks semantically interpret captured bytes. Native profile/model
    // admission is still required; this writer cannot certify live hardware.
    if(validate_payloads) {
        if(!registeredFileComponentRecords(parts,records))return false;
    } else {
        if(duplicate_component_identity || parts.size()!=components.size())return false;
        std::map<std::string,uint32_t> schemas;
        for(const auto &entry:components) {
            if(!parts.count(entry.first))return false;
            schemas.emplace(entry.first,entry.second.comp.fileSchema());
        }
        if(!fileComponentRecords(parts,schemas,records))return false;
    }
    // Qualification callbacks may settle on a new schema. The directory and
    // already encoded binding must certify the same completed record version.
    for(const auto &binding:machine.bindings) {
        const auto native=components.find(binding.record);
        if(native==components.end() || binding.schema!=native->second.comp.fileSchema())return false;
    }

    word(static_cast<uint32_t>(id.drives.size()));
    unsigned previous=0;size_t total_files=0;
    for(const auto &drive:id.drives) {
        if(drive.files.size()>256-total_files)return false;
        total_files+=drive.files.size();
        if(drive.letter<'A' || drive.letter>'Z' || drive.letter<=previous ||
           drive.host_path.empty() || drive.host_path.front()!='/' ||
           (drive.host_path!="/" && !manifestRelative(drive.host_path.substr(1))) ||
           drive.files.size()>UINT32_MAX)return false;
        previous=drive.letter;bytes.push_back(char(drive.letter));
        if(!text(drive.host_path))return false;
        flag(true);text("plain");word(static_cast<uint32_t>(drive.files.size()));
        std::string last;
        for(const auto &file:drive.files) {
            if(!manifestRelative(file.path) || (!last.empty() && file.path<=last) || file.sha256.size()!=32 || !text(file.path))return false;
            last=file.path;
            for(unsigned i=0;i<8;++i)bytes.push_back(char((file.size>>(8*i))&255));
            bytes+=file.sha256;
            if(bytes.size()>65536)return false;
        }
    }
    if(!text(id.program))return false;
    bytes+=id.program_sha256;
    if(bytes.size()+records.size()>65536)return false;
    bytes+=records;out.swap(bytes);return true;
}

// Encode only the final DYLS manifest array. The live owner must supply the
// validated exact-build/profile/drive/program prefix and explicit strict schemas.
bool SaveState::fileComponentRecords(const Checkpoint &parts,
        const std::map<std::string,uint32_t> &schemas, std::string &out)
{
    if(parts.empty() || parts.size()>1024 || parts.size()!=schemas.size())return false;
    std::string bytes;
    auto word=[&](uint32_t value) {
        for(unsigned i=0;i<4;++i)bytes.push_back(char((value>>(8*i))&255));
    };
    word(static_cast<uint32_t>(parts.size()));
    for(const auto &part:parts) {
        const auto schema=schemas.find(part.first);
        if(!captureEntryName(part.first) || schema==schemas.end() || !schema->second ||
           part.second.size()>UINT32_MAX || bytes.size()+16+part.first.size()>65536)return false;
        word(static_cast<uint32_t>(part.first.size()));bytes+=part.first;
        word(schema->second);word(static_cast<uint32_t>(part.second.size()));
        uint32_t crc=crc32(0L,Z_NULL,0);
        // zlib's length parameter is uInt; raw component lengths are u32 here.
        crc=crc32(crc,reinterpret_cast<const Bytef*>(part.second.data()),
                  static_cast<uInt>(part.second.size()));
        word(crc);
    }
    out.swap(bytes);return true;
}
#endif

#if defined(unix) || defined(__APPLE__)
namespace {
voidpf ZCALLBACK captureZipReadOpen(voidpf opaque, const void *, int mode)
{
    auto &file = *static_cast<CaptureZipFD *>(opaque);
    if (file.opened || (mode & ZLIB_FILEFUNC_MODE_WRITE)) return nullptr;
    file.opened = true;
    return opaque;
}
uLong ZCALLBACK captureZipFDRead(voidpf opaque, voidpf, void *data, uLong count)
{
    auto &file = *static_cast<CaptureZipFD *>(opaque);
    if (file.failed || file.position > file.limit) { file.failed = true; return 0; }
    count = static_cast<uLong>(std::min<uint64_t>(count, file.limit-file.position));
    if(file.snapshot) {
        memcpy(data,file.snapshot->data()+size_t(file.position),count);
        file.position+=count;return count;
    }
    ssize_t result;
    do {
        result = pread(file.fd, data, count, static_cast<off_t>(file.position));
    } while (result < 0 && errno == EINTR);
    if (result < 0) { file.failed = true; return 0; }
    file.position += static_cast<uint64_t>(result);
    return static_cast<uLong>(result);
}
}
#endif

struct SaveState::ArchiveRead::Impl {
    Result state = Result::pending;
    Checkpoint bytes;
    std::string manifest;
    std::string manifest_entry;
    std::string snapshot,digest;
#if defined(unix) || defined(__APPLE__)
    CaptureZipFD file;
    struct stat before = {};
    unzFile archive = nullptr;
    std::map<std::string,bool> seen;
    size_t entries = 0, index = 0, total = 0, raw_limit;
    Impl(int fd, const std::vector<std::string> &names, size_t file_limit, size_t raw, const std::string &entry)
        : manifest_entry(entry), file{fd,0}, entries(names.size()+1), raw_limit(raw)
    {
        if ((entry!="manifest.json" && entry!="manifest.dyls") || !file_limit || file_limit > 67108864 || raw > 67108864 ||
            names.empty() || names.size() > 1024) { fail(); return; }
        for (const auto &name : names)
            if (!captureEntryName(name) || !bytes.emplace(name,std::string()).second) {
                fail(); return;
            }
        if (fstat(fd,&before) || !S_ISREG(before.st_mode) || before.st_size <= 0 ||
            static_cast<uint64_t>(before.st_size) > file_limit) { fail(); return; }
        file.limit = static_cast<uint64_t>(before.st_size);
        // ZIP decode and receipt identity share one bounded owned byte image.
        // Never reopen the name or decode live bytes after hashing another image.
        snapshot.resize(size_t(file.limit));size_t copied=0;
        while(copied<snapshot.size()) {
            ssize_t n=pread(fd,&snapshot[copied],std::min<size_t>(65536,snapshot.size()-copied),off_t(copied));
            if(n<0 && errno==EINTR)continue;
            if(n<=0){fail();return;}copied+=size_t(n);
        }
        struct stat acquired{};
        if(fstat(fd,&acquired) || acquired.st_size!=before.st_size ||
           acquired.st_mtime!=before.st_mtime || acquired.st_ctime!=before.st_ctime){fail();return;}
        file.snapshot=&snapshot;
        zlib_filefunc64_def io = {};
        io.zopen64_file = captureZipReadOpen; io.zread_file = captureZipFDRead;
        io.zwrite_file = captureZipWrite; io.ztell64_file = captureZipTell;
        io.zseek64_file = captureZipSeek; io.zclose_file = captureZipClose;
        io.zerror_file = captureZipError; io.opaque = &file;
        archive = unzOpen2_64("capability-fd", &io);
        unz_global_info64 global = {};
        if (!archive || unzGetGlobalInfo64(archive,&global) != UNZ_OK ||
            global.number_entry != entries || global.size_comment ||
            unzGoToFirstFile(archive) != UNZ_OK) fail();
    }
    ~Impl() { if (archive) unzClose(archive); }
    void fail() {
        if (archive) { unzClose(archive); archive = nullptr; }
        bytes.clear(); manifest.clear(); state = Result::failed;
    }
    void advance() {
        if (state != Result::pending) return;
        try {
            unz_file_info64 info = {};
            char name_buffer[129] = {};
            if (unzGetCurrentFileInfo64(archive,&info,name_buffer,sizeof(name_buffer),
                nullptr,0,nullptr,0) != UNZ_OK || !info.size_filename ||
                info.size_filename > 128 || strlen(name_buffer) != info.size_filename ||
                (info.flag & 1) || info.compression_method != 0 ||
                info.uncompressed_size != info.compressed_size) { fail(); return; }
            const std::string name(name_buffer);
            const bool is_manifest = name == manifest_entry;
            if ((!is_manifest && !bytes.count(name)) || !seen.emplace(name,true).second ||
                info.uncompressed_size > (is_manifest ? 65536 : raw_limit-total) ||
                (is_manifest && !info.uncompressed_size)) { fail(); return; }
            if (unzOpenCurrentFile(archive) != UNZ_OK) { fail(); return; }
            std::string value(static_cast<size_t>(info.uncompressed_size), '\0');
            size_t offset = 0;
            while (offset < value.size()) {
                const int count = unzReadCurrentFile(archive,&value[offset],
                    static_cast<unsigned>(std::min<size_t>(65536,value.size()-offset)));
                if (count <= 0) { fail(); return; }
                offset += static_cast<size_t>(count);
            }
            char extra;
            const int end = unzReadCurrentFile(archive,&extra,1);
            const int closed_entry = unzCloseCurrentFile(archive);
            if (end != 0 || closed_entry != UNZ_OK) { fail(); return; }
            if (is_manifest) manifest = std::move(value);
            else { total += value.size(); bytes.at(name) = std::move(value); }
            ++index;
            const int next = unzGoToNextFile(archive);
            if (index < entries) {
                if (next != UNZ_OK) fail();
                return;
            }
            if (next != UNZ_END_OF_LIST_OF_FILE || manifest.empty()) { fail(); return; }
            const int closed = unzClose(archive); archive = nullptr;
            struct stat after;
            if (closed != UNZ_OK || file.failed || fstat(file.fd,&after) ||
                after.st_size != before.st_size || after.st_mtime != before.st_mtime ||
                after.st_ctime != before.st_ctime) { fail(); return; }
            CapturePNG::SHA256 hash;char sum[65];
            hash.update(reinterpret_cast<const uint8_t*>(snapshot.data()),snapshot.size());
            hash.finish(sum);digest.assign(sum,64);
            state = Result::complete;
        } catch (...) { fail(); }
    }
#else
    Impl(int, const std::vector<std::string> &, size_t, size_t, const std::string &) { state = Result::failed; }
    void advance() {}
#endif
};

SaveState::ArchiveRead::ArchiveRead(int fd, const std::vector<std::string> &names,
                                  size_t file_limit, size_t raw_limit, const std::string &manifest_entry)
    : impl(new Impl(fd,names,file_limit,raw_limit,manifest_entry)) {}
SaveState::ArchiveRead::~ArchiveRead() = default;
bool SaveState::ArchiveRead::identity(std::string &sha256,uint64_t &size) const {
    if(impl->state!=Result::complete || impl->digest.size()!=64)return false;
    sha256=impl->digest;size=impl->snapshot.size();return true;
}

SaveState::ArchiveRead::Result SaveState::ArchiveRead::step()
{
    impl->advance();
    return impl->state;
}
const SaveState::Checkpoint &SaveState::ArchiveRead::parts() const
{
    static const Checkpoint empty;
    return impl->state == Result::complete ? impl->bytes : empty;
}
const std::string &SaveState::ArchiveRead::manifest() const
{
    static const std::string empty;
    return impl->state == Result::complete ? impl->manifest : empty;
}

bool SaveState::readCaptureArchive(int fd, const std::vector<std::string> &names,
                Checkpoint &parts, std::string &manifest, size_t file_limit,
                size_t raw_limit)
{
    try {
        ArchiveRead read(fd,names,file_limit,raw_limit);
        ArchiveRead::Result result;
        do { result = read.step(); } while (result == ArchiveRead::Result::pending);
        if (result != ArchiveRead::Result::complete) return false;
        Checkpoint next = read.parts();
        std::string next_manifest = read.manifest();
        parts.swap(next); manifest.swap(next_manifest);
        return true;
    } catch (...) { return false; }
}

struct SaveState::ArchiveWrite::Impl {
    const Checkpoint &parts;
    const std::string &manifest;
    std::string manifest_entry;
    Checkpoint::const_iterator next;
    Result state = Result::pending;
    bool manifest_done = false;
#if defined(unix) || defined(__APPLE__)
    CaptureZipFD file;
    zipFile archive = nullptr;
    Impl(int fd, const Checkpoint &p, const std::string &m, size_t limit, const std::string &entry)
        : parts(p), manifest(m), manifest_entry(entry), next(p.begin()), file{fd, limit} {
        if ((entry!="manifest.json" && entry!="manifest.dyls") || m.empty() || m.size() > 65536 || p.empty() || p.size() > 1024 ||
            !limit || limit > 67108864 || m.size() > limit) {
            state = Result::failed; return;
        }
        size_t raw = m.size();
        for (const auto &part : p) {
            if (!captureEntryName(part.first) || part.second.size() > limit-raw) {
                state = Result::failed; return;
            }
            raw += part.second.size();
        }
        struct stat info;
        if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size != 0 ||
            info.st_nlink != 1) state = Result::failed;
    }
    ~Impl() { if (archive) zipClose(archive, nullptr); }
    Result fail() {
        state = Result::failed;
        if (archive) { zipClose(archive, nullptr); archive = nullptr; }
        return state;
    }
    Result step() {
        if (state != Result::pending) return state;
        if (!archive) {
            zlib_filefunc64_def io = {};
            io.zopen64_file = captureZipOpen; io.zread_file = captureZipRead;
            io.zwrite_file = captureZipWrite; io.ztell64_file = captureZipTell;
            io.zseek64_file = captureZipSeek; io.zclose_file = captureZipClose;
            io.zerror_file = captureZipError; io.opaque = &file;
            archive = zipOpen2_64("capability-fd", APPEND_STATUS_CREATE, nullptr, &io);
            if (!archive) return fail();
        }
        if (manifest_done && next == parts.end()) {
            const int closed = zipClose(archive, nullptr); archive = nullptr;
            struct stat info;
            if (closed != ZIP_OK || file.failed || fsync(file.fd) ||
                fstat(file.fd, &info) || info.st_size < 0 ||
                static_cast<uint64_t>(info.st_size) > file.limit) return fail();
            return state = Result::complete;
        }
        const std::string &name = manifest_done ? next->first : manifestName();
        const std::string &bytes = manifest_done ? next->second : manifest;
        zip_fileinfo metadata = {};
        if (zipOpenNewFileInZip64(archive, name.c_str(), &metadata,
                                  nullptr,0,nullptr,0,nullptr,0,0,0) != ZIP_OK)
            return fail();
        const bool wrote = zipWriteInFileInZip(archive, bytes.data(),
                                   static_cast<unsigned>(bytes.size())) == ZIP_OK;
        const int closed = zipCloseFileInZip(archive);
        if (!wrote || closed != ZIP_OK || file.failed) return fail();
        if (manifest_done) ++next; else manifest_done = true;
        return state;
    }
    const std::string &manifestName() const {
        const std::string &name = manifest_entry;
        return name;
    }
#else
    Impl(int, const Checkpoint &p, const std::string &m, size_t, const std::string &entry)
        : parts(p), manifest(m), manifest_entry(entry), next(p.begin()) { state = Result::failed; }
    Result step() { return state; }
#endif
};
SaveState::ArchiveWrite::ArchiveWrite(int fd, const Checkpoint &parts,
                                    const std::string &manifest, size_t limit, const std::string &manifest_entry)
    : impl(new Impl(fd, parts, manifest, limit, manifest_entry)) {}
SaveState::ArchiveWrite::~ArchiveWrite() = default;
SaveState::ArchiveWrite::Result SaveState::ArchiveWrite::step() {
    try { return impl->step(); }
    catch (...) {
#if defined(unix) || defined(__APPLE__)
        return impl->fail();
#else
        return impl->state = Result::failed;
#endif
    }
}
bool SaveState::writeCaptureArchive(int fd, const Checkpoint &parts,
                                   const std::string &manifest, size_t file_limit)
{
    try {
        ArchiveWrite writer(fd, parts, manifest, file_limit);
        auto state = ArchiveWrite::Result::pending;
        while (state == ArchiveWrite::Result::pending) state = writer.step();
        return state == ArchiveWrite::Result::complete;
    } catch (...) { return false; }
}

SaveState::ArchivePublication SaveState::publishCaptureArchive(
        int root_fd, int staging_fd, const std::string &staging,
        const std::string &name, size_t file_limit)
{
#if defined(unix) || defined(__APPLE__)
    // This is publication of an already closed/verified ZIP, not archive
    // validation. Root admission and exclusive directory ownership are required
    // before calling: the stat/link/unlink sequence is not a hostile-root guard.
    auto basename = [](const std::string &value) {
        // The admitted parent FD owns path resolution. A basename is an
        // ordinary OS filename, not an ASCII archive-entry identifier. Length
        // limits are enforced by the filesystem; reject only path escape/NUL.
        return !value.empty() && value != "." && value != ".." &&
               value.find('/') == std::string::npos &&
               value.find('\0') == std::string::npos;
    };
    if (!basename(staging) || !basename(name) || staging == name ||
        !file_limit || file_limit > 67108864) return ArchivePublication::denied;
    struct stat root, file, path;
    if (fstat(root_fd, &root) || !S_ISDIR(root.st_mode) ||
        fstat(staging_fd, &file) || !S_ISREG(file.st_mode) || file.st_nlink != 1 ||
        file.st_size <= 0 || static_cast<uint64_t>(file.st_size) > file_limit ||
        fstatat(root_fd, staging.c_str(), &path, AT_SYMLINK_NOFOLLOW) ||
        !S_ISREG(path.st_mode) || path.st_dev != file.st_dev || path.st_ino != file.st_ino)
        return ArchivePublication::denied;
    // Flush before the only publication effect. linkat is atomic no-clobber:
    // unlike rename, an existing file/symlink/directory is never replaced.
    if (fsync(staging_fd) || linkat(root_fd, staging.c_str(), root_fd, name.c_str(), 0))
        return ArchivePublication::denied;
    // From this point the artifact exists. Never erase it to simulate rollback.
    const bool cleanup_failed = unlinkat(root_fd, staging.c_str(), 0) != 0;
    // Publication already happened: persist its directory entry even when the
    // private staging name could not be removed. Preserve both independent facts.
    const bool durability_unknown = fsync(root_fd) != 0;
    if (cleanup_failed && durability_unknown)
        return ArchivePublication::published_cleanup_failed_durability_unknown;
    if (cleanup_failed) return ArchivePublication::published_cleanup_failed;
    if (durability_unknown) return ArchivePublication::published_durability_unknown;
    return ArchivePublication::published;
#else
    (void)root_fd; (void)staging_fd; (void)staging; (void)name; (void)file_limit;
    return ArchivePublication::denied;
#endif
}

struct SaveState::ArchiveSave::Impl {
    Capture capture;
    int root_fd, staging_fd;
    std::string staging, name, manifest;
    std::string manifest_entry="manifest.json";
    size_t file_limit, raw_limit;
    Stage stage = Stage::serialize;
    Result result = Result::pending;
    ArchivePublication publication = ArchivePublication::denied;
    bool canceled = false;
    std::unique_ptr<ArchiveRead> verify;
    std::unique_ptr<ArchiveWrite> writer;
    ManifestBuilder builder;
    Impl(SaveState &owner, int root, int fd, const std::string &temporary,
         const std::string &output, const std::string &metadata, size_t file, size_t raw)
        : capture(owner.beginCapture(raw,true)), root_fd(root), staging_fd(fd),
          staging(temporary), name(output), manifest(metadata), file_limit(file), raw_limit(raw) {}
    void finish(Result value) {
        writer.reset();
        verify.reset();
        result = value;
        stage = Stage::done;
    }
    void advance() {
        if (result != Result::pending) return;
        // Publish is terminal in this low-level pipeline. The public job must
        // retain a finalize stage/lease and report cancellation after publish
        // as partial, never unlinking a published artifact.
        if (canceled) { finish(Result::canceled); return; }
        try {
            // Captured schemas/readiness remain bound through the final publish
            // turn, not only while constructing metadata. Never replay capture.
            if(stage!=Stage::serialize && !capture.qualificationCurrent()) {
                finish(Result::failed);return;
            }
            switch (stage) {
            case Stage::serialize: {
                const auto state = capture.step();
                if (state == Capture::Result::failed) finish(Result::failed);
                else if (state == Capture::Result::complete) stage = Stage::metadata;
                break;
            }
            case Stage::metadata:
                if(!capture.qualificationCurrent()){finish(Result::failed);break;}
                if (builder && !builder(capture.parts(),manifest)) {
                    finish(Result::failed); break;
                }
                if(!capture.qualificationCurrent()){finish(Result::failed);break;}
                if (manifest.empty() || manifest.size()>65536) {
                    finish(Result::failed); break;
                }
                stage = Stage::write;
                break;
            case Stage::write: {
                // Constructor validates only; each subsequent turn writes one
                // entry or closes the ZIP. Never drain all entries in one turn.
                if (!writer) {
                    writer.reset(new ArchiveWrite(staging_fd,capture.parts(),manifest,file_limit,manifest_entry));
                    break;
                }
                const auto state=writer->step();
                if (state==ArchiveWrite::Result::failed) finish(Result::failed);
                else if (state==ArchiveWrite::Result::complete) {
                    writer.reset();
                    std::vector<std::string> names;
                    for (const auto &entry : capture.parts()) names.push_back(entry.first);
                    verify.reset(new ArchiveRead(staging_fd,names,file_limit,raw_limit,manifest_entry));
                    stage = Stage::verify;
                }
                break;
            }
            case Stage::verify: {
                const auto state = verify->step();
                if (state == ArchiveRead::Result::failed) finish(Result::failed);
                else if (state == ArchiveRead::Result::complete) {
                    if (verify->manifest() != manifest || verify->parts() != capture.parts())
                        finish(Result::failed);
                    else { verify.reset(); stage = Stage::publish; }
                }
                break;
            }
            case Stage::publish:
                publication = publishCaptureArchive(root_fd,staging_fd,staging,name,file_limit);
                finish(publication == ArchivePublication::published ? Result::saved : Result::failed);
                break;
            case Stage::done: break;
            }
        } catch (...) { finish(Result::failed); }
    }
};
SaveState::ArchiveSave::ArchiveSave(SaveState &owner, int root_fd, int staging_fd,
        const std::string &staging, const std::string &name, const std::string &manifest,
        size_t file_limit, size_t raw_limit)
    : impl(new Impl(owner,root_fd,staging_fd,staging,name,manifest,file_limit,raw_limit)) {}
SaveState::ArchiveSave::ArchiveSave(SaveState &owner, int root_fd, int staging_fd,
        const std::string &staging, const std::string &name, ManifestBuilder builder,
        size_t file_limit, size_t raw_limit, const std::string &manifest_entry)
    : impl(new Impl(owner,root_fd,staging_fd,staging,name,"",file_limit,raw_limit)) {
    impl->builder=std::move(builder);
    impl->manifest_entry=manifest_entry;
}
SaveState::ArchiveSave::~ArchiveSave() = default;
SaveState::ArchiveSave::Result SaveState::ArchiveSave::step() {
    impl->advance(); return impl->result;
}
void SaveState::ArchiveSave::cancel() { impl->canceled = true; }
SaveState::ArchiveSave::Stage SaveState::ArchiveSave::stage() const { return impl->stage; }
SaveState::ArchivePublication SaveState::ArchiveSave::publication() const { return impl->publication; }

// Incremental serialization reuses the same ordered registry as checkpoints
// and disk slots. No guest execution or registry mutation is allowed by the
// caller while this cursor exists. Failed captures expose no partial snapshot.
SaveState::Capture::Capture(SaveState &owner_, size_t limit_, bool file_payload_)
    : owner(owner_), limit(limit_), file_payload(file_payload_)
{
    for (const auto &entry : owner.components) names.push_back(entry.first);
}

SaveState::Capture::Capture(Capture &&other)
    : owner(other.owner), limit(other.limit), total(other.total), index(other.index), file_payload(other.file_payload),
      names(std::move(other.names)), schemas(std::move(other.schemas)), bytes(std::move(other.bytes)), state(other.state)
{
    // Moving transfers the continuation; the old handle can never replay a
    // serializer or mistake a moved-out registry for an empty successful save.
    other.bytes.clear();
    other.state = Result::failed;
}

bool SaveState::Capture::qualificationCurrent() const
{
    if(owner.duplicate_component_identity || state!=Result::complete || !file_payload || owner.components.size()!=schemas.size())return false;
    for(const auto &entry:owner.components) {
        const auto found=schemas.find(entry.first);
        if(found==schemas.end() || entry.second.comp.fileSchema()!=found->second)return false;
        const char *reason=entry.second.comp.fileCaptureRetentionRejection();
        if(!reason || *reason || entry.second.comp.fileSchema()!=found->second)return false;
    }
    // Readiness/schema queries are owner callbacks too: they can invalidate
    // registration while returning an otherwise qualified answer.
    return !owner.duplicate_component_identity && owner.components.size()==schemas.size();
}

SaveState::Capture::Result SaveState::Capture::step()
{
    if (state != Result::pending) return state;
    try {
        if(file_payload && owner.duplicate_component_identity)throw Error("duplicate component identity");
        if (owner.components.size() != names.size()) throw Error("registry changed");
        size_t name_index = 0;
        for (const auto &entry : owner.components)
            if (entry.first != names[name_index++]) throw Error("registry changed");
        // Strict persistence cannot infer qualification from a successful
        // legacy stream (the default getFileBytes delegates to getBytes).
        // Check the whole registry before the first serializer and again at
        // each held native turn: a later owner must not be silently skipped.
        if (file_payload) {
            const bool initial_qualification=schemas.empty();
            for (const auto &entry : owner.components) {
                const char *reason = initial_qualification?entry.second.comp.fileStateRejection():entry.second.comp.fileCaptureRetentionRejection();
                if (!reason || *reason) throw Error("strict component unqualified");
                const uint32_t schema=entry.second.comp.fileSchema();
                if(!schema)throw Error("strict component schema unavailable");
                const auto found=schemas.find(entry.first);
                if(found==schemas.end())schemas.emplace(entry.first,schema);
                else if(found->second!=schema)throw Error("strict component schema changed");
            }
        }
        if (index == names.size()) return state = Result::complete;
        auto &component = owner.components.at(names[index]).comp;
        if(file_payload) {
            const char *reason=component.fileStateRejection();
            if(!reason || *reason)throw Error("strict component unqualified");
        }
        CaptureBuffer buffer(limit - total);
        std::ostream stream(&buffer);
        if(file_payload)component.getFileBytes(stream);else component.getBytes(stream);
        if (!stream || buffer.exceeded()) throw Error("component serialization failed");
        auto data = buffer.take();
        if (data.size() > limit - total) throw Error("capture limit");
        // A ready owner and a successful stream do not prove that the produced
        // logical record is decodable. Validate the completed immutable record
        // before exposing it to cross-component validation or manifest writing.
        if(file_payload && !component.validateFileBytes(data))
            throw Error("invalid captured component record");

        total += data.size();
        bytes.emplace(names[index], std::move(data));
        ++index;
        if (index == names.size()) {
            // The final serializer can invalidate native qualification too.
            // Completion must not bypass the next-turn readiness check merely
            // because there is no next component to serialize.
            if(file_payload)for(const auto &entry:owner.components) {
                const char *reason=entry.second.comp.fileStateRejection();
                if(!reason || *reason)throw Error("strict component unqualified");
                if(entry.second.comp.fileSchema()!=schemas.at(entry.first))
                    throw Error("strict component schema changed");
            }
            if(file_payload)for(const auto &entry:owner.components)
                if(!entry.second.comp.validateCapturedFiles(bytes))
                    throw Error("inconsistent captured components");
            // Validation is a component-owned callback too. Never certify a
            // snapshot after its validator changed registry/readiness/schema.
            if(file_payload) {
                if(owner.duplicate_component_identity)throw Error("duplicate component identity");
                if(owner.components.size()!=names.size())throw Error("registry changed");
                size_t final_index=0;
                for(const auto &entry:owner.components) {
                    if(entry.first!=names[final_index++])throw Error("registry changed");
                    const char *reason=entry.second.comp.fileStateRejection();
                    if(!reason || *reason || entry.second.comp.fileSchema()!=schemas.at(entry.first))
                        throw Error("strict component qualification changed");
                }
            }
            state = Result::complete;
        }
    } catch (...) {
        bytes.clear();
        state = Result::failed;
    }
    return state;
}

// The debugger owns admission and lifetime. Unlike GUI slots these operations
// never prompt, remount from an external archive, or run flagged_restore.
// Only internally produced bytes are admitted. A load failure is NOT rollback.
bool SaveState::checkpointSave(Checkpoint &parts, size_t limit) {
    try {
        auto capture = beginCapture(limit);
        Capture::Result result;
        do { result = capture.step(); } while (result == Capture::Result::pending);
        if (result != Capture::Result::complete) return false;
        // Preserve the previous checkpoint even if cursor setup/copy allocates.
        Checkpoint next = capture.parts();
        parts.swap(next);
        return true;
    } catch (...) { return false; }
}
static bool checkpoint_loading = false;
bool SaveState::checkpointLoad(const Checkpoint &parts) {
    if (parts.size() != components.size()) return false;
    for (const auto &entry : components)
        if (!parts.count(entry.first)) return false;
#if C_DEBUG && C_DEBUG_LUA
    if(!Debugger_LuaPrepareRestore())return false;
#endif
    struct Loading { Loading() {checkpoint_loading=true;} ~Loading() {checkpoint_loading=false;} } loading;
    try {
        for (const auto &entry : components) {
            std::istringstream stream(parts.at(entry.first), std::ios::in | std::ios::binary);
            stream.exceptions(std::ios::badbit | std::ios::failbit);
            entry.second.comp.setBytes(stream);
            if (stream.peek() != std::char_traits<char>::eof()) return false;
        }
    } catch (...) { return false; }
    return true;
}

void SaveState::registerComponent(const std::string& uniqueName, Component& comp) {
	if(!components.insert(std::make_pair(uniqueName, CompData(comp))).second)
        duplicate_component_identity=true;
}

#define CASESENSITIVITY (0)
#define MAXFILENAME (256)

void zipSetCurrentTime(zip_fileinfo &zi) {
	zi.dosDate = 0;
	zi.internal_fa = 0;
	zi.external_fa = 0;
	zi.tmz_date.tm_sec = 0;
	zi.tmz_date.tm_min = 0;
	zi.tmz_date.tm_hour = 0;
	zi.tmz_date.tm_mday = 0;
	zi.tmz_date.tm_mon = 0;
	zi.tmz_date.tm_year = 0;

	time_t tm_t = time(NULL);
	struct tm* filedate = localtime(&tm_t);
	if (filedate != NULL) {
		zi.tmz_date.tm_sec  = filedate->tm_sec;
		zi.tmz_date.tm_min  = filedate->tm_min;
		zi.tmz_date.tm_hour = filedate->tm_hour;
		zi.tmz_date.tm_mday = filedate->tm_mday;
		zi.tmz_date.tm_mon  = filedate->tm_mon;
		zi.tmz_date.tm_year = filedate->tm_year;
	}
}

#ifdef __APPLE__
// In darwin and perhaps other BSD variants off_t is a 64 bit value, hence no need for specific 64 bit functions
#define FOPEN_FUNC(filename, mode) fopen(filename, mode)
#define FTELLO_FUNC(stream) ftello(stream)
#define FSEEKO_FUNC(stream, offset, origin) fseeko(stream, offset, origin)
#else
#define FOPEN_FUNC(filename, mode) fopen64(filename, mode)
#define FTELLO_FUNC(stream) ftello64(stream)
#define FSEEKO_FUNC(stream, offset, origin) fseeko64(stream, offset, origin)
#endif

int flagged_backup(char *zip);
int flagged_restore(char* zip);

int zipOutOpenFile(zipFile zf,const char *zfname,zip_fileinfo &zi,const bool compress) {
	const int opt_compress_level = compress ? 9 : 0;

	return zipOpenNewFileInZip3_64(zf,zfname,&zi,
		NULL,0,NULL,0,NULL/* comment*/,
		(opt_compress_level != 0) ? Z_DEFLATED : 0,
		opt_compress_level,0,
		-MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY,
		NULL/*password*/,0/*crcFile*/,1/*zip64*/);
}

void SaveState::save(size_t slot) { //throw (Error)
	if (slot >= SLOT_COUNT*MAX_PAGE)  return;
#ifdef C_SDL2
        SDL_PauseAudioDevice(SDL2_AudioDevice, 0);
#else
        SDL_PauseAudio(0);
#endif
	bool save_err=false;
	if((MEM_TotalPages()*4096/1024/1024)>1024) {
		LOG_MSG("Stopped. 1 GB is the maximum memory size for saving/loading states.");
		notifyError("Unsupported memory size for saving states.", false);
		return;
	}
	bool compresssaveparts = static_cast<Section_prop *>(control->GetSection("dosbox"))->Get_bool("compresssaveparts");
	const char *save_remark = "";
#if !defined(HX_DOS)
	if (auto_save_state)
		save_remark = "Auto-save";
	else if (!noremark_save_state) {
		/* NTS: tinyfd_inputBox() returns a string from an internal statically declared char array.
		 *      It is not necessary to free the return string, but it is important to understand that
		 *      the next call to tinyfd_inputBox() will obliterate the previously returned string.
		 *      See src/libs/tinyfiledialogs/tinyfiledialogs.c line 5069 --J.C. */
		/* NTS: The code was originally written to declare save_remark as char* default assigned to string
		 *      constant "", but GCC (rightfully so) complains you're pointing char* at something that
		 *      is stored const by the compiler. "save_remark" is not modified past this point, so it
		 *      has been changed to const char* and the return value of tinyfd_inputBox() is given to
		 *      a local temporary char* string where the modification can be made, and *then* assigned
		 *      to the const char* string for the rest of this function. */
		bool fs=GFX_IsFullscreen();
		if (fs) GFX_SwitchFullScreen();
		MAPPER_ReleaseAllKeys();
		GFX_LosingFocus();
		GFX_ReleaseMouse();
		char *new_remark = tinyfd_inputBox("Save state", "Please enter remark for the state (optional; 30 characters maximum). Click the Cancel button to cancel the saving.", " ");
		MAPPER_ReleaseAllKeys();
		GFX_LosingFocus();
		if (fs&&!GFX_IsFullscreen()) GFX_SwitchFullScreen();
		if (new_remark==NULL) return;
		new_remark=trim(new_remark);
		if (strlen(new_remark)>30) new_remark[30]=0;
		save_remark = new_remark;
	}
#endif
	int errclose;
	std::string path;
	bool Get_Custom_SaveDir(std::string& savedir);
	if(!Get_Custom_SaveDir(path)) {
        path = working_dir + CROSS_FILESPLIT + "save";
        Cross::CreateDir(path);
    }
    path += CROSS_FILESPLIT;

	std::string temp, save2;
	std::stringstream slotname;
	slotname << slot+1;
	temp=path;
	std::string save=use_save_file&&savefilename.size()?savefilename:temp+slotname.str()+".sav";
    LOG_MSG("Saving state to slot: %d (%s)", (int)slot + 1, save.c_str());

	zipFile zf;
	{
		const char *global_comment = "DOSBox-X save state";
		zlib_filefunc64_def ffunc;
#ifdef USEWIN32IOAPI
		fill_win32_filefunc64A(&ffunc);
#else
		fill_fopen64_filefunc(&ffunc);
#endif
		remove(save.c_str());
		zf = zipOpen2_64(save.c_str(),APPEND_STATUS_CREATE,&global_comment,&ffunc);
	}
	if (zf == NULL) { save_err = true; goto done; }

	{
		zip_fileinfo zi; zipSetCurrentTime(zi);
		if ((errclose=zipOutOpenFile(zf,"DOSBox-X_Version",zi,compresssaveparts)) != ZIP_OK) { save_err = true; goto done; }
		zip_ostreambuf zos(zf); std::ostream emulatorversion(&zos);

		emulatorversion << "DOSBox-X " << VERSION << " (" << SDL_STRING << ")" << std::endl << GetPlatform(true) << std::endl << UPDATED_STR;
		/* 2025/01/12: Backwards compat: The old code compressed data to zlib, even though the ZIP support code
		 *             already applies compression. This is to tell the old code that we did not compress the
		 *             data (the ZIP support code did though). */
		emulatorversion << std::endl << "No compression";

		if ((errclose=zos.close()) != ZIP_OK) { save_err = true; goto done; }
	}
	{
		zip_fileinfo zi; zipSetCurrentTime(zi);
		if ((errclose=zipOutOpenFile(zf,"Program_Name",zi,compresssaveparts)) != ZIP_OK) { save_err = true; goto done; }
		zip_ostreambuf zos(zf); std::ostream programname(&zos);

		programname << RunningProgram;

		if ((errclose=zos.close()) != ZIP_OK) { save_err = true; goto done; }
	}
	{
		zip_fileinfo zi; zipSetCurrentTime(zi);
		if ((errclose=zipOutOpenFile(zf,"Memory_Size",zi,compresssaveparts)) != ZIP_OK) { save_err = true; goto done; }
		zip_ostreambuf zos(zf); std::ostream memorysize(&zos);

		memorysize << std::to_string( MEM_TotalPages());

		if ((errclose=zos.close()) != ZIP_OK) { save_err = true; goto done; }
	}
	{
		zip_fileinfo zi; zipSetCurrentTime(zi);
		if ((errclose=zipOutOpenFile(zf,"Machine_Type",zi,compresssaveparts)) != ZIP_OK) { save_err = true; goto done; }
		zip_ostreambuf zos(zf); std::ostream machinetype(&zos);

		machinetype << getType();

		if ((errclose=zos.close()) != ZIP_OK) { save_err = true; goto done; }
	}
	{
		zip_fileinfo zi; zipSetCurrentTime(zi);
		if ((errclose=zipOutOpenFile(zf,"Time_Stamp",zi,compresssaveparts)) != ZIP_OK) { save_err = true; goto done; }
		zip_ostreambuf zos(zf); std::ostream timestamp(&zos);

		timestamp << getTime(true);

		if ((errclose=zos.close()) != ZIP_OK) { save_err = true; goto done; }
	}
	{
		zip_fileinfo zi; zipSetCurrentTime(zi);
		if ((errclose=zipOutOpenFile(zf,"Save_Remark",zi,compresssaveparts)) != ZIP_OK) { save_err = true; goto done; }
		zip_ostreambuf zos(zf); std::ostream saveremark(&zos);

		saveremark << std::string(save_remark);

		if ((errclose=zos.close()) != ZIP_OK) { save_err = true; goto done; }
	}
	for (CompEntry::iterator i = components.begin(); i != components.end(); ++i) {
		zip_fileinfo zi; zipSetCurrentTime(zi);
		if ((errclose=zipOutOpenFile(zf,i->first.c_str(),zi,compresssaveparts)) != ZIP_OK) { save_err = true; goto done; }
		zip_ostreambuf zos(zf); std::ostream ss(&zos);

		i->second.comp.getBytes(ss);

		if ((errclose=zos.close()) != ZIP_OK) { save_err = true; goto done; }
	}

done:
	if (zf != NULL) {
		errclose = zipClose(zf,NULL);
		if (errclose != ZIP_OK) save_err = true;
	}

	if (!dos_kernel_disabled) flagged_backup((char *)save.c_str());

	if (save_err)
		notifyError(MSG_Get("SAVE_FAILED"));
	else
		LOG_MSG("[%s]: Saved. (Slot %d)", getTime().c_str(), (int)slot+1);
}

void savestatecorrupt(const char* part) {
    if (checkpoint_loading) throw SaveState::Error(part);
	LOG_MSG("Save state corrupted! Program in inconsistent state! - %s", part);
	systemmessagebox("Error", MSG_Get("SAVE_CORRUPTED"),"ok","error", 1);
}

bool confres=false;
std::string loadstate_detail_saved;
std::string loadstate_detail_current;
bool loadstateconfirm(int ind) {
	if (ind<0||ind>4) return false;
	confres=true;
	GUI_Shortcut(23+ind);
	bool ret=confres;
	confres=false;
	return ret;
}

void SaveState::load(size_t slot) const { //throw (Error)
#if C_DEBUG && C_DEBUG_LUA
    if(!Debugger_LuaPrepareRestore())return;
#endif
	//	if (isEmpty(slot)) return;
	bool load_err=false;
	if((MEM_TotalPages()*4096/1024/1024)>1024) {
		LOG_MSG("Stopped. 1 GB is the maximum memory size for saving/loading states.");
		notifyError("Unsupported memory size for loading states.", false);
		return;
	}
#ifdef C_SDL2
        SDL_PauseAudioDevice(SDL2_AudioDevice, 0);
#else
        SDL_PauseAudio(0);
#endif
	std::string path;
	int err;
	bool Get_Custom_SaveDir(std::string& savedir);
	if(!Get_Custom_SaveDir(path)) {
        path = working_dir + CROSS_FILESPLIT + "save";
    }
    path += CROSS_FILESPLIT;

	std::string temp;
	temp = path;
	std::stringstream slotname;
	slotname << slot+1;
	std::string save=use_save_file&&savefilename.size()?savefilename:temp+slotname.str()+".sav";
	std::ifstream check_slot;
	check_slot.open(save.c_str(), std::ifstream::in);
	if(check_slot.fail()) {
		LOG_MSG("No saved slot - %d (%s)",(int)slot+1,save.c_str());
		notifyError(use_save_file&&savefilename.size()?"The selected save file is currently empty.":"The selected save slot is an empty slot.", false);
		load_err=true;
		return;
	}
	check_slot.close();
    LOG_MSG("Loading state from slot: %d (%s)", (int)slot + 1, save.c_str());

	unz_file_info64 file_info;
	unzFile zf;
	{
		zlib_filefunc64_def ffunc;
#ifdef USEWIN32IOAPI
		fill_win32_filefunc64A(&ffunc);
#else
		fill_fopen64_filefunc(&ffunc);
#endif
		zf = unzOpen2_64(save.c_str(),&ffunc);
	}
	if (zf == NULL) { load_err=true; goto done; }

	{
		if ((err=unzLocateFile(zf,"DOSBox-X_Version",1/*case sensitive*/)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzOpenCurrentFile(zf)) != UNZ_OK) { load_err=true; goto done; }
		zip_istreambuf zis(zf);

		char buffer[4096];
		std::streamsize sz = zis.xsgetn((zip_istreambuf::char_type*)buffer,sizeof(buffer)-1); buffer[sz] = 0;

		char *p;
		if (strstr(buffer, "\nNo compression") != NULL) {
			/* 2025/01/12: Removal of this string is required to match version string below even if now ignored */
			p=strrchr(buffer, '\n');
			if (p!=NULL) *p=0;
		}
		p=strrchr(buffer, '\n'); /* Remove i.e. "Linux" */
		if (p!=NULL) *p=0;
		std::string emulatorversion = std::string("DOSBox-X ") + VERSION + std::string(" (") + SDL_STRING + std::string(")");
		if (strcasecmp(buffer,emulatorversion.c_str())) {
			loadstate_detail_saved = strlen(buffer) ? std::string(buffer) : std::string("(none)");
			loadstate_detail_current = emulatorversion;
			if(!force_load_state&&!loadstateconfirm(0)) {
				LOG_MSG("Aborted. Check your DOSBox-X version: %s",buffer);
				load_err=true;
				goto done;
			}
		}

		if ((err=zis.close()) != ZIP_OK) { load_err=true; goto done; }
	}

	{
		if ((err=unzLocateFile(zf,"Program_Name",1/*case sensitive*/)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzOpenCurrentFile(zf)) != UNZ_OK) { load_err=true; goto done; }
		zip_istreambuf zis(zf);

		char buffer[4096];
		size_t length = (size_t)zis.xsgetn((zip_istreambuf::char_type*)buffer,sizeof(buffer)-1); buffer[length] = 0;

		if (!length||(size_t)length!=RunningProgram.size()||strncmp(buffer,RunningProgram.c_str(),length)) {
			buffer[length]='\0';
			loadstate_detail_saved = length ? std::string(buffer) : std::string("(none)");
			loadstate_detail_current = RunningProgram.empty() ? std::string("(none)") : RunningProgram;
			if(!force_load_state&&!loadstateconfirm(1)) {
				LOG_MSG("Aborted. Check your program name: %s",buffer);
				load_err=true;
				goto done;
			}
			if (length<9) {
				static char pname[9];
				if (length) {
					strncpy(pname,buffer,length);
					pname[length]=0;
				} else
					strcpy(pname, "DOSBOX-X");
				RunningProgram=pname;
				void GFX_SetTitle(int32_t cycles, int frameskip, Bits timing, bool paused);
				GFX_SetTitle(-1,-1,-1,false);
			}
		}

		if ((err=zis.close()) != ZIP_OK) { load_err=true; goto done; }
	}

	{
		if ((err=unzLocateFile(zf,"Memory_Size",1/*case sensitive*/)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzOpenCurrentFile(zf)) != UNZ_OK) { load_err=true; goto done; }
		zip_istreambuf zis(zf);

		char buffer[4096];
		size_t length = (size_t)zis.xsgetn((zip_istreambuf::char_type*)buffer,sizeof(buffer)-1); buffer[length] = 0;

		char str[10];
		itoa((int)MEM_TotalPages(), str, 10);
		if(!length||(size_t)length!=strlen(str)||strncmp(buffer,str,length)) {
			buffer[length]='\0';
			{
				char tmp[32];
				int saved_mb = length ? (atoi(buffer)*4096/1024/1024) : 0;
				int current_mb = (int)MEM_TotalPages()*4096/1024/1024;
				snprintf(tmp,sizeof(tmp),"%d MB",saved_mb);
				loadstate_detail_saved = tmp;
				snprintf(tmp,sizeof(tmp),"%d MB",current_mb);
				loadstate_detail_current = tmp;
			}
			if(!force_load_state&&!loadstateconfirm(2)) {
				int size=atoi(buffer)*4096/1024/1024;
				LOG_MSG("Aborted. Check your memory size: %d MB", size);
				load_err=true;
				goto done;
			}
		}

		if ((err=zis.close()) != ZIP_OK) { load_err=true; goto done; }
	}

	{
		if ((err=unzLocateFile(zf,"Machine_Type",1/*case sensitive*/)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzOpenCurrentFile(zf)) != UNZ_OK) { load_err=true; goto done; }
		zip_istreambuf zis(zf);

		char buffer[4096];
		size_t length = (size_t)zis.xsgetn((zip_istreambuf::char_type*)buffer,sizeof(buffer)-1); buffer[length] = 0;

		char str[20];
		strcpy(str, getType().c_str());
		if(!length||(size_t)length!=strlen(str)||strncmp(buffer,str,length)) {
			buffer[length]='\0';
			loadstate_detail_saved = length ? std::string(buffer) : std::string("(none)");
			loadstate_detail_current = std::string(str);
			if(!force_load_state&&!loadstateconfirm(3)) {
				LOG_MSG("Aborted. Check your machine type: %s",buffer);
				load_err=true;
				goto done;
			}
		}

		if ((err=zis.close()) != ZIP_OK) { load_err=true; goto done; }
	}

	for (CompEntry::const_iterator i = components.begin(); i != components.end(); ++i) {
		if ((err=unzLocateFile(zf,i->first.c_str(),1/*case sensitive*/)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) != UNZ_OK) { load_err=true; goto done; }
		if ((err=unzOpenCurrentFile(zf)) != UNZ_OK) { load_err=true; goto done; }
		zip_istreambuf zis(zf); std::istream ss(&zis);

		i->second.comp.setBytes(ss);

		if ((err=zis.close()) != ZIP_OK) { load_err=true; goto done; }
	}

done:
	if (zf != NULL) {
		err = unzClose(zf);
		if (err != UNZ_OK) load_err = true;
	}

	if (!dos_kernel_disabled) flagged_restore((char *)save.c_str());
	if (!load_err) LOG_MSG("[%s]: Loaded. (Slot %d)", getTime().c_str(), (int)slot+1);
}

bool SaveState::isEmpty(size_t slot) const {
	if (slot >= SLOT_COUNT*MAX_PAGE) return true;
	std::string path;
	bool Get_Custom_SaveDir(std::string& savedir);
	if(Get_Custom_SaveDir(path)) {
		path+=CROSS_FILESPLIT;
	} else {
		extern std::string capturedir;
		const size_t last_slash_idx = capturedir.find_last_of("\\/");
		if (std::string::npos != last_slash_idx) {
			path = capturedir.substr(0, last_slash_idx);
		} else {
			path = ".";
		}
		path += CROSS_FILESPLIT;
		path +="save";
		path += CROSS_FILESPLIT;
	}
	std::string temp;
	temp = path;
	std::stringstream slotname;
	slotname << slot+1;
	std::string save=temp+slotname.str()+".sav";
	std::ifstream check_slot;
	check_slot.open(save.c_str(), std::ifstream::in);
	return check_slot.fail();
}

void SaveState::removeState(size_t slot) const {
	if (slot >= SLOT_COUNT*MAX_PAGE) return;
	std::string path;
	bool Get_Custom_SaveDir(std::string& savedir);
	if(Get_Custom_SaveDir(path)) {
		path+=CROSS_FILESPLIT;
	} else {
		extern std::string capturedir;
		const size_t last_slash_idx = capturedir.find_last_of("\\/");
		if (std::string::npos != last_slash_idx) {
			path = capturedir.substr(0, last_slash_idx);
		} else {
			path = ".";
		}
		path += CROSS_FILESPLIT;
		path +="save";
		path += CROSS_FILESPLIT;
	}
	std::string temp;
	temp = path;
	std::stringstream slotname;
	slotname << slot+1;
	std::string save=temp+slotname.str()+".sav";
	std::ifstream check_slot;
	check_slot.open(save.c_str(), std::ifstream::in);
	if(check_slot.fail()) {
		LOG_MSG("No saved slot - %d (%s)",(int)slot+1,save.c_str());
		notifyError("The selected save slot is an empty slot.", false);
		return;
	}
	if (loadstateconfirm(4)) {
		check_slot.close();
		remove(save.c_str());
		check_slot.open(save.c_str(), std::ifstream::in);
		if (!check_slot.fail()) notifyError("Failed to remove the state in the save slot.");
		if (page!=GetGameState()/SaveState::SLOT_COUNT)
			SetGameState((int)slot);
		else
			refresh_slots();
	}
}

std::string SaveState::getName(size_t slot, bool nl) const {
	if (slot >= SLOT_COUNT*MAX_PAGE) return "["+std::string(MSG_Get("EMPTY_SLOT"))+"]";
	std::string path;
	bool Get_Custom_SaveDir(std::string& savedir);
	if(Get_Custom_SaveDir(path)) {
		path+=CROSS_FILESPLIT;
	} else {
		extern std::string capturedir;
		const size_t last_slash_idx = capturedir.find_last_of("\\/");
		if (std::string::npos != last_slash_idx) {
			path = capturedir.substr(0, last_slash_idx);
		} else {
			path = ".";
		}
		path += CROSS_FILESPLIT;
		path +="save";
		path += CROSS_FILESPLIT;
	}
	std::string temp;
	temp = path;
	std::stringstream slotname;
	slotname << slot+1;
	std::string save=nl&&use_save_file&&savefilename.size()?savefilename:temp+slotname.str()+".sav";
	std::ifstream check_slot;
	check_slot.open(save.c_str(), std::ifstream::in);
	if (check_slot.fail()) return nl?"(Empty state)":"["+std::string(MSG_Get("EMPTY_SLOT"))+"]";
	check_slot.close();

	unzFile zf;
	{
		zlib_filefunc64_def ffunc;
#ifdef USEWIN32IOAPI
		fill_win32_filefunc64A(&ffunc);
#else
		fill_fopen64_filefunc(&ffunc);
#endif
		zf = unzOpen2_64(save.c_str(),&ffunc);
	}
	if (zf == NULL) return "(Error slot)";

	int err;
	std::string ret;
	char buffer1[4096];
	unz_file_info64 file_info;

	if (	(err=unzLocateFile(zf,"Program_Name",1/*case sensitive*/)) == UNZ_OK &&
		(err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) == UNZ_OK) {
		if ((err=unzOpenCurrentFile(zf)) == UNZ_OK) {
			zip_istreambuf zis(zf);
			size_t length = (size_t)zis.xsgetn((zip_istreambuf::char_type*)buffer1,sizeof(buffer1)-1); buffer1[length] = 0;
			zis.close();
			ret += nl?"Program: "+(!strlen(buffer1)?"-":std::string(buffer1))+"\n":"[Program: "+std::string(buffer1)+"]";
		}
	}

	if (	(err=unzLocateFile(zf,"Time_Stamp",1/*case sensitive*/)) == UNZ_OK &&
		(err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) == UNZ_OK) {
		if ((err=unzOpenCurrentFile(zf)) == UNZ_OK) {
			zip_istreambuf zis(zf);
			size_t length = (size_t)zis.xsgetn((zip_istreambuf::char_type*)buffer1,sizeof(buffer1)-1); buffer1[length] = 0;
			zis.close();
			ret += nl?"Timestamp: "+(!strlen(buffer1)?"-":std::string(buffer1))+"\n":" ("+std::string(buffer1)+")";
		}
	}

	if (	(err=unzLocateFile(zf,"Save_Remark",1/*case sensitive*/)) == UNZ_OK &&
		(err=unzGetCurrentFileInfo64(zf,&file_info,NULL,0,NULL,0,NULL,0)) == UNZ_OK) {
		if ((err=unzOpenCurrentFile(zf)) == UNZ_OK) {
			zip_istreambuf zis(zf);
			size_t length = (size_t)zis.xsgetn((zip_istreambuf::char_type*)buffer1,sizeof(buffer1)-1); buffer1[length] = 0;
			zis.close();
			if (length != 0) ret += nl?"Remark: "+(!strlen(buffer1)?"-":std::string(buffer1))+"\n":" - "+std::string(buffer1);
		}
	}
    unzClose(zf);
	return ret;
}
