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
 *  GNU Library General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#include "printer.h"
#include <new>

#if C_PRINTER

#include <math.h>
#include <cmath>
#include <memory>
#include <type_traits>
#include <limits>
#include <cstring>
#include <sys/stat.h>

#include "logging.h"
#include "setup.h"
#include "mapper.h"
#include "dosbox.h"
#include "printer_if.h"
#include "support.h"
#include "cross.h"
#include <cstdarg>
#include "printer_charmaps.h"
#include "control.h"
#include "pic.h" // for timeout
#include "jfont.h"
#include "timer.h"
#include "render.h"
#include "dos_inc.h"
#include "../../ints/int10.h"
#include "sdlmain.h"

#include <output/output_ttf.h>

#if defined(USE_TTF)
extern unsigned char DOSBoxTTFbi[48868];
extern bool printfont;
extern void resetFontSize();
extern FT_Face GetTTFFace(FT_Library,std::shared_ptr<std::vector<unsigned char>>&);
#endif
extern std::string GetDOSBoxXPath(bool withexe=false);
extern bool CheckBoxDrawing(uint8_t c1, uint8_t c2, uint8_t c3, uint8_t c4);
extern bool CodePageGuestToHostUTF16(uint16_t *d/*CROSS_LEN*/,const char *s/*CROSS_LEN*/);
extern bool systemmessagebox(char const * aTitle, char const * aMessage, char const * aDialogType, char const * aIconType, int aDefaultButton);
extern bool isDBCSCP(), isKanji1(uint8_t chr);
extern void GFX_CaptureMouse(void);
extern std::map<int, int> lowboxdrawmap;
extern uint16_t cpMap[512], cpMap_PC98[256];
extern bool showdbcs, dbcs_sbcs, autoboxdraw;
extern bool halfwidthkana, mouselocked;

static CPrinter* defaultPrinter = NULL;

#define PARAM16(I) ((uint16_t)(params[I+1] << 8) | params[I])
#define PIXX ((Bitu)floor(curX*dpi+0.5))
#define PIXY ((Bitu)floor(curY*dpi+0.5))

static uint16_t confdpi, confwidth, confheight;
static Bitu printer_timout;
static bool timeout_dirty;
static std::string document_path;
static std::string font_path;
static std::string device;
static char confoutputDevice[50];
static bool confmultipageOutput, shellhide;
static int printdbcs;
static std::string actstd, acterr;

bool PRINTER_DescribeService(SaveState::FileMachineOwner &out) {
    const size_t methodLength=strnlen(confoutputDevice,sizeof(confoutputDevice));
    if(methodLength==sizeof(confoutputDevice) || printdbcs < -1 || printdbcs > 1)return false;
    SaveState::FileMachineOwner model;
    model.instance="printer0";model.model="dosbox-x.printer-service";
    model.model_schema=3;model.hardware=false;
    const auto number=[&](const char *name,uint64_t value,bool boolean=false){
        SaveState::FileMachineValue field;field.name=name;field.number=value;
        field.type=boolean?SaveState::FileMachineValue::Type::boolean:SaveState::FileMachineValue::Type::unsigned_integer;
        model.configuration.push_back(field);
    };
    const auto text=[&](const char *name,const std::string &value){
        SaveState::FileMachineValue field;field.name=name;field.text=value;
        field.type=SaveState::FileMachineValue::Type::text;model.configuration.push_back(field);
    };
    // Nested payload capability is explicit in the resolved owner model. These
    // are wire schemas, not evidence that the runtime profile is qualified.
    text("engine_schema","PSc04");text("output_job_schema","PJo01");text("current_font_schema","PF02");
    text("future_font_schema","PFr01");
    number("dpi",confdpi);number("width_tenths_inch",confwidth);number("height_tenths_inch",confheight);
    number("timeout_ms",printer_timout);number("multipage",confmultipageOutput,true);
    number("shell_hide",shellhide,true);
    text("dbcs_mode",printdbcs<0?"auto":(printdbcs?"on":"off"));
    text("output_method",std::string(confoutputDevice,methodLength));
    text("document_path",document_path);text("font_path",font_path);text("device",device);
    text("action_default",actstd);text("action_error",acterr);
    for(const auto &field:model.configuration)
        if(field.type==SaveState::FileMachineValue::Type::text && field.text.find('\0')!=std::string::npos)return false;
    out=std::move(model);return true;
}

// Resolved printer-service inputs. Does not construct a printer, open output,
// invoke actions or schedule a timeout; owners install those contributions once.
bool PRINTER_CheckpointConfig(std::string &bytes,bool capture,bool apply) {
    if(capture){
        const size_t methodLength=strnlen(confoutputDevice,sizeof(confoutputDevice));
        if(methodLength==sizeof(confoutputDevice) || printdbcs < -1 || printdbcs > 1)return false;
        std::string out("PSv01",5);
        auto number=[&](uint64_t value,unsigned count){for(unsigned i=0;i<count;++i)out.push_back(char(value>>(8*i)));};
        number(confdpi,2);number(confwidth,2);number(confheight,2);number(printer_timout,8);
        number(confmultipageOutput,1);number(shellhide,1);number(printdbcs+1,1);
        const std::string values[]={std::string(confoutputDevice,methodLength),document_path,font_path,device,actstd,acterr};
        for(const auto &value:values){
            if(value.size()>UINT32_MAX || value.find('\0')!=std::string::npos)return false;
            number(value.size(),4);out+=value;
        }
        bytes.swap(out);return true;
    }
    if(bytes.size()<22 || bytes.compare(0,5,"PSv01"))return false;
    size_t at=5;
    auto number=[&](unsigned count){uint64_t value=0;for(unsigned i=0;i<count;++i)value|=uint64_t(uint8_t(bytes[at++]))<<(8*i);return value;};
    const auto dpi=number(2),width=number(2),height=number(2),timeout=number(8);
    const auto multipage=number(1),hide=number(1),dbcs=number(1);
    if(timeout>std::numeric_limits<Bitu>::max() || multipage>1 || hide>1 || dbcs>2)return false;
    std::string values[6];
    for(auto &value:values){
        if(bytes.size()-at<4)return false;
        const auto size=number(4);
        if(size>bytes.size()-at)return false;
        value=bytes.substr(at,size);at+=size;
        if(value.find('\0')!=std::string::npos)return false;
    }
    if(at!=bytes.size() || values[0].size()>=sizeof(confoutputDevice))return false;
    if(apply){
        confdpi=uint16_t(dpi);confwidth=uint16_t(width);confheight=uint16_t(height);printer_timout=Bitu(timeout);
        confmultipageOutput=multipage!=0;shellhide=hide!=0;printdbcs=int(dbcs)-1;
        memset(confoutputDevice,0,sizeof(confoutputDevice));memcpy(confoutputDevice,values[0].data(),values[0].size());
        document_path.swap(values[1]);font_path.swap(values[2]);device.swap(values[3]);actstd.swap(values[4]);acterr.swap(values[5]);
    }
    return true;
}

void UpdateDefaultPrinterFont() {
    if (defaultPrinter!=NULL) {
        defaultPrinter->updateFont();
    }
}

void CPrinter::FillPalette(uint8_t redmax, uint8_t greenmax, uint8_t bluemax, uint8_t colorID, SDL_Palette* pal)
{
	float red = (float)redmax / (float)30.9;
    float green = (float)greenmax / (float)30.9;
    float blue = (float)bluemax / (float)30.9;

	uint8_t colormask = colorID<<=5;

	for(int i = 0; i < 32; i++) {
		pal->colors[i+colormask].r = 255 - (uint8_t)floor(red * (float)i);
		pal->colors[i+colormask].g = 255 - (uint8_t)floor(green * (float)i);
		pal->colors[i+colormask].b = 255 - (uint8_t)floor(blue * (float)i);
	}
}

extern std::string prtlist;

void CPrinter::getPrinterContext() {
#if defined (WIN32) && !defined(_WIN32_WINDOWS)
    if (device.size()&&device!="-") {
        printerDC = CreateDC("WINSPOOL", device.c_str(), NULL, NULL);
        return;
    }

	// Show Print dialog to obtain a printer device context
    PRINTDLG pd;
    pd.lStructSize = sizeof(PRINTDLG);
    pd.hDevMode = (HANDLE) NULL;
    pd.hDevNames = (HANDLE) NULL;
    pd.Flags = PD_RETURNDC;
    pd.hwndOwner = NULL;
    pd.hDC = (HDC) NULL;
    pd.nFromPage = 1;
    pd.nToPage = 1;
    pd.nMinPage = 0;
    pd.nMaxPage = 0;
    pd.nCopies = 1;
    pd.hInstance = NULL;
    pd.lCustData = 0L;
    pd.lpfnPrintHook = (LPPRINTHOOKPROC) NULL;
    pd.lpfnSetupHook = (LPSETUPHOOKPROC) NULL;
    pd.lpPrintTemplateName = (LPSTR) NULL;
    pd.lpSetupTemplateName = (LPSTR) NULL;
    pd.hPrintTemplate = (HANDLE) NULL;
    pd.hSetupTemplate = (HANDLE) NULL;
    if (PrintDlg(&pd)) printerDC = pd.hDC;
    else printerDC = NULL;
#endif
}

CPrinter::CPrinter(RestoreDestination) {
    // Failure leaves an empty, destructible destination. No global decoder reset.
    if(FT_Init_FreeType(&FTlib))FTlib=nullptr;
}

std::unique_ptr<CPrinter> CPrinter::StageStateCore(const std::string &bytes) {
    // Detached preparation has no live effects. Allocation refusal must use the
    // same admission result as native construction failure, with RAII disposing
    // any page/face/library already staged. Do not catch failures after install.
    try {
        std::unique_ptr<CPrinter> staged(new CPrinter(RestoreDestination{}));
        if(!staged->FTlib || !staged->restoreStateCore(bytes,true))return nullptr;
        return staged;
    } catch(const std::bad_alloc &) {
        return nullptr;
    }
}

CPrinter::CPrinter(uint16_t dpi, uint16_t width, uint16_t height, char* output, bool multipageOutput) 
{
	if (FT_Init_FreeType(&FTlib))
	{
		LOG(LOG_MISC,LOG_ERROR)("PRINTER: Unable to init Freetype2. Printing disabled");
		page = NULL;
	}
	else
	{
		this->dpi = dpi;
		this->output = output;
		this->multipageOutput = multipageOutput;

		defaultPageWidth = (double)width / (double)10;
		defaultPageHeight = (double)height / (double)10;

		// Create page
		page = SDL_CreateRGBSurface(SDL_SWSURFACE, (int)(defaultPageWidth*dpi), (int)(defaultPageHeight*dpi), 8, 0, 0, 0, 0);

		// Set a grey palette
		SDL_Palette* palette = page->format->palette;
		
		for (Bitu i = 0; i < 32; i++)
		{
			palette->colors[i].r = 255;
			palette->colors[i].g = 255;
			palette->colors[i].b = 255;
		}
		// 0 = all white needed for logic 000
		FillPalette(  0,   0,   0, 1, palette);
		// 1 = magenta* 001
		FillPalette(  0, 255,   0, 1, palette);
		// 2 = cyan*    010
		FillPalette(255,   0,   0, 2, palette);
		// 3 = "violet" 011
		FillPalette(255, 255,   0, 3, palette);
		// 4 = yellow*  100
		FillPalette(  0,   0, 255, 4, palette);
		// 5 = red      101
		FillPalette(  0, 255, 255, 5, palette);
		// 6 = green    110
		FillPalette(255,   0, 255, 6, palette);
		// 7 = black    111
		FillPalette(255, 255, 255, 7, palette);

		// yyyxxxxx bit pattern: yyy=color xxxxx = intensity: 31=max
		// Printing colors on top of each other ORs them and gets the
		// correct resulting color.
		// i.e. magenta on blank page yyy=001
		// then yellow on magenta 001 | 100 = 101 = red
		
		color = COLOR_BLACK;
		
		curFont = NULL;
		charRead = false;
		autoFeed = false;
		outputHandle = NULL;

		resetPrinter();

		LOG(LOG_MISC,LOG_NORMAL)("PRINTER: Enabled");
	}
}

void CPrinter::resetPrinterHard()
{
	charRead = false;
	resetPrinter();
}

static uint32_t lasttick = 0;
static uint8_t lastchar = 0, last2 = 0, last3 = 0;
static bool lastlead = false, lastbox = true;
static bool box2 = false, box3 = false;
// Shared lead/box-drawing decoder history; tick is the original input timestamp,
// not rebased on capture/restore. The clock owner restores its own coordinate.
bool PRINTER_CheckpointInput(std::string &bytes,bool capture,bool apply) {
    if(capture){
        std::string output("PI01",4);
        for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(lasttick>>shift));
        for(uint8_t value:{lastchar,last2,last3})output.push_back(char(value));
        for(bool value:{lastlead,lastbox,box2,box3})output.push_back(char(value));
        bytes.swap(output);return true;
    }
    if(bytes.size()!=15 || bytes.compare(0,4,"PI01"))return false;
    for(unsigned i=11;i<15;++i)if(uint8_t(bytes[i])>1)return false;
    uint32_t tick=0;
    for(unsigned shift=0;shift<32;shift+=8)tick|=uint32_t(uint8_t(bytes[4+shift/8]))<<shift;
    if(apply){
        lasttick=tick;lastchar=uint8_t(bytes[8]);last2=uint8_t(bytes[9]);last3=uint8_t(bytes[10]);
        lastlead=bytes[11]!=0;lastbox=bytes[12]!=0;box2=bytes[13]!=0;box3=bytes[14]!=0;
    }
    return true;
}

void CPrinter::resetPrinter()
{
		color = COLOR_BLACK;
		curX = curY = 0.0;
		ESCSeen = false;
		FSSeen = false;
		ESCCmd = 0;
		numParam = neededParam = 0;
		topMargin = leftMargin = 0.0;
		rightMargin = pageWidth = defaultPageWidth;
		bottomMargin = pageHeight = defaultPageHeight;
		lineSpacing = (double)1 / 6;
		cpi = 10.0;
		curCharTable = 1;
		style = 0;
		extraIntraSpace = 0.0;
		printUpperContr = true;
		bitGraph.remBytes = 0;
		densk = 0;
		densl = 1;
		densy = 2;
		densz = 3;
		charTables[0] = 0; // Italics
		charTables[1] = charTables[2] = charTables[3] = dos.loaded_codepage;
		definedUnit = -1;
		multipoint = false;
		multiPointSize = 0.0;
		multicpi = 0.0;
		hmi = -1.0;
		msb = 255;
		numPrintAsChar = 0;
		LQtypeFace = courier;
		lasttick = 0;
		lastchar = last2 = last3 = 0;
		lastlead = box2 = box3 = false;

		selectCodepage(charTables[curCharTable]);

		updateFont();

		newPage(false,true);

		// Default tabs => Each eight characters
		for (Bitu i = 0; i < 32; i++)
			horiztabs[i] = i * 8 * (1 / (double)cpi);
		numHorizTabs = 32;
		numVertTabs = 255;
}


CPrinter::~CPrinter(void)
{
    // Discard detached/private preparation without publishing output. Normal
    // host-owned jobs retain the existing finish-on-destruction behavior.
    if(!postScriptCleanupPath.empty()){
        if(remove(postScriptCleanupPath.c_str()))
            LOG_MSG("PRINTER: pending output cleanup failed: %s",postScriptCleanupPath.c_str());
    }
    if(postScriptJobPrivate && outputHandle){fclose(static_cast<FILE*>(outputHandle));outputHandle=nullptr;}
    else finishMultipage();
	if (page != NULL)
	{
		SDL_FreeSurface(page);
		page = NULL;
	}
    // A detached destination can own a library before it owns a page. Release
    // the face before its backing bytes and the library on every lifecycle path.
    if(curFont){FT_Done_Face(curFont);curFont=nullptr;}
    checkpointFontBytes.reset();
    if(FTlib){FT_Done_FreeType(FTlib);FTlib=nullptr;}
#if defined (WIN32)
	if (printerDC) DeleteDC(printerDC);
#endif
}

void CPrinter::selectCodepage(uint16_t cp)
{
	const uint16_t* mapToUse = NULL;

	Bitu i = 0;
#if defined(USE_TTF)
    if (TTF_using() && dos.loaded_codepage == cp)
        mapToUse = cpMap;
    else
#endif
        while(charmap[i].codepage != 0)
        {
            if(charmap[i].codepage == cp)
            {
                mapToUse = charmap[i].map;
                break;
            }
            i++;
        }
    if(mapToUse == NULL)
    {
		LOG(LOG_MISC,LOG_WARN)("Unsupported codepage %i. Using CP437 instead.", cp);
		selectCodepage(437);
		return;
	}
	for (int i = 0; i < 256; i++)
		curMap[i] = mapToUse[i];
}

// One ordinary font resolver for runtime reload and future-resource inventory.
// Search order, DBCS predicates and native open failures are intentionally shared.
static bool PrinterUsesDBCSFontFallback() {
    return (printdbcs==1 || (printdbcs==-1 && (isJEGAEnabled() || IS_DOSV ||
            ((TTF_using() || showdbcs)
#if defined(USE_TTF)
             && dbcs_sbcs
#endif
            )))) && (IS_PC98_ARCH || isDBCSCP());
}

static FT_Face ResolvePrinterFont(FT_Library library,Typeface typeface,bool dbcs) {
    FT_Face face=nullptr;
	std::string fontName, basedir = font_path;
    if (!basedir.empty() && basedir.back()!='\\' && basedir.back()!='/')
        basedir += CROSS_FILESPLIT;

    switch(typeface)
	{
	    case roman:
		    fontName = basedir + "roman.ttf";
		    break;
	    case sansserif:
		    fontName = basedir + "sansserif.ttf";
		    break;
	    case courier:
		    fontName = basedir + "courier.ttf";
		    break;
	    case script:
		    fontName = basedir + "script.ttf";
		    break;
	    case ocra:
	    case ocrb:;
		    fontName = basedir + "ocra.ttf";
		    break;
	    default:
		    fontName = basedir + "roman.ttf";
	}
    std::string exepath=GetDOSBoxXPath();
    struct stat wstat;
    if (stat(fontName.c_str(),&wstat)) {
        std::string configfont, resfont, name = fontName;
        configfont = Cross::GetPlatformConfigDir();
        configfont += fontName;
        fontName = configfont;
        if (stat(fontName.c_str(),&wstat)) {
            fontName = name;
            resfont = Cross::GetPlatformResDir();
            resfont += fontName;
            fontName = resfont;
            if (stat(fontName.c_str(),&wstat) && exepath.size()) fontName = exepath + CROSS_FILESPLIT + name;
        }
    }
    if (dbcs && stat(fontName.c_str(),&wstat)) {
        fontName = basedir + "SarasaGothicFixed.ttf";
        if (stat(fontName.c_str(),&wstat)) {
            std::string configfont, resfont, name = fontName;
            configfont = Cross::GetPlatformConfigDir();
            configfont += fontName;
            fontName = configfont;
            if (stat(fontName.c_str(),&wstat)) {
                fontName = name;
                resfont = Cross::GetPlatformResDir();
                resfont += fontName;
                fontName = resfont;
                if (stat(fontName.c_str(),&wstat) && exepath.size()) fontName = exepath + CROSS_FILESPLIT + name;
                if (stat(fontName.c_str(),&wstat)) {
                    fontName = "SarasaGothicFixed.ttf";
                    if (stat(fontName.c_str(),&wstat)) {
                        std::string configfont, resfont, name = fontName;
                        configfont = Cross::GetPlatformConfigDir();
                        configfont += fontName;
                        fontName = configfont;
                        if (stat(fontName.c_str(),&wstat)) {
                            fontName = name;
                            resfont = Cross::GetPlatformResDir();
                            resfont += fontName;
                            fontName = resfont;
                            if (stat(fontName.c_str(),&wstat) && exepath.size()) fontName = exepath + CROSS_FILESPLIT + name;
                        }
                    }
                }
            }
        }
    }

	if (FT_New_Face(library, fontName.c_str(), 0, &face))
	{
        std::string oldfont=fontName;
#if defined(WIN32)
        const char* windir = "C:\\WINDOWS";
        if(stat(windir,&wstat) || !(wstat.st_mode & S_IFDIR)) {
            TCHAR dir[MAX_PATH] = {};
            if (GetWindowsDirectory(dir, MAX_PATH))
                windir=dir;
        }
        basedir = std::string(windir) + "\\fonts\\";
#else
        basedir = "/usr/share/fonts/";
#endif
        switch (typeface)
        {
            case roman:
#if defined(WIN32)
                fontName = basedir + "times.ttf";
#else
                fontName = basedir + "liberation-serif/LiberationSerif-Regular.ttf";
                if(stat(fontName.c_str(),&wstat)) fontName = basedir + "truetype/liberation/LiberationSerif-Regular.ttf";
#endif
                break;
            case sansserif:
#if defined(WIN32)
                fontName = basedir + "arial.ttf";
#else
                fontName = basedir + "liberation-sans/LiberationSans-Regular.ttf";
                if(stat(fontName.c_str(),&wstat)) fontName = basedir + "truetype/liberation/LiberationSans-Regular.ttf";
#endif
                break;
            case courier:
#if defined(WIN32)
                fontName = basedir + "cour.ttf";
#else
                fontName = basedir + "liberation-mono/LiberationMono-Regular.ttf";
                if(stat(fontName.c_str(),&wstat)) fontName = basedir + "truetype/liberation/LiberationMono-Regular.ttf";
#endif
                break;
            case script:
                fontName = basedir + "freescpt.ttf";
                break;
            case ocra:
            case ocrb:
                fontName = basedir + "ocraext.ttf";
                break;
            default:
#if defined(WIN32)
                fontName = basedir + "times.ttf";
#else
                fontName = basedir + "liberation-serif/LiberationSerif-Regular.ttf";
                if(stat(fontName.c_str(),&wstat)) fontName = basedir + "truetype/liberation/LiberationSerif-Regular.ttf";
#endif
        }
        if (FT_New_Face(library, fontName.c_str(), 0, &face)
#if defined(USE_TTF)
        && FT_New_Memory_Face(library, DOSBoxTTFbi, sizeof(DOSBoxTTFbi), 0, &face)
#endif
        ) {
            //LOG(LOG_MISC,LOG_ERROR)("Unable to load font %s", fontName);
            LOG_MSG("Unable to load font %s (or %s)", oldfont.c_str(), fontName.c_str());
            face = NULL;
        }
	}

    return face;
}

static FT_Face ResolvePrinterFont(FT_Library library,Typeface typeface) {
    return ResolvePrinterFont(library,typeface,PrinterUsesDBCSFontFallback());
}

// Future dependency contribution, not the selected-face PF02 snapshot. Canonical
// family order: roman/default, sansserif, courier, script, ocra/ocrb. Each has
// non-DBCS then DBCS search. Missing resources are explicit (zero byte length).
// No font replacement, output, decoder reset or guest scheduling during capture.
bool CPrinter::checkpointFutureFonts(std::string &bytes) const {
    if(!FTlib)return false;
    if(checkpointFutureFontBank){
        std::string out("PFr01",5);
        for(const auto &entry:*checkpointFutureFontBank){
            if(entry.size()>UINT32_MAX)return false;
            for(unsigned shift=0;shift<32;shift+=8)out.push_back(char(uint32_t(entry.size())>>shift));
            out+=entry;
        }
        bytes.swap(out);return true;
    }
    std::string out("PFr01",5);
    const Typeface families[]={roman,sansserif,courier,script,ocra};
    const auto capture=[&](FT_Face raw)->bool {
        std::unique_ptr<std::remove_pointer<FT_Face>::type,decltype(&FT_Done_Face)> face(raw,FT_Done_Face);
        uint64_t size=0;
        if(face){
            if(!face->stream || !face->stream->size)return false;
            size=face->stream->size;
            if(size>size_t(std::numeric_limits<FT_Long>::max()) || size>UINT32_MAX)return false;
        }
        for(unsigned shift=0;shift<32;shift+=8)out.push_back(char(uint32_t(size)>>shift));
        if(!size)return true;
        auto stream=face->stream;
        const auto at=out.size();
        if(size>out.max_size()-at)return false;
        out.resize(at+size);
        if(stream->read){
            if(stream->read(stream,0,reinterpret_cast<unsigned char*>(&out[at]),size)!=size)return false;
        }else{
            if(!stream->base)return false;
            memcpy(&out[at],stream->base,size);
        }
        return true;
    };
    for(auto family:families)for(bool dbcs:{false,true})
        if(!capture(ResolvePrinterFont(FTlib,family,dbcs)))return false;
    // Selected TTF factory can supersede every ordinary family at a future
    // refresh. Capture separately even when the current face is ordinary.
#if defined(USE_TTF)
    std::shared_ptr<std::vector<unsigned char>> backing;
    if(!capture(GetTTFFace(FTlib,backing)))return false;
#else
    if(!capture(nullptr))return false;
#endif
    bytes.swap(out);return true;
}

// Validate complete dependency bank using destination FreeType before replacing
// the live bank. No future font is selected and no current face is changed here.
static bool StagePrinterFutureFonts(const std::string &bytes,FT_Library library,
                                   std::shared_ptr<std::vector<std::string>> &result) {
    if(!library || bytes.size()<5 || bytes.compare(0,5,"PFr01"))return false;
    auto bank=std::make_shared<std::vector<std::string>>();
    bank->reserve(11);size_t at=5;
    for(unsigned i=0;i<11;++i){
        if(bytes.size()-at<4)return false;
        uint32_t length=0;
        for(unsigned shift=0;shift<32;shift+=8)length|=uint32_t(uint8_t(bytes[at++]))<<shift;
        if(length>bytes.size()-at || length>size_t(std::numeric_limits<FT_Long>::max()))return false;
        bank->push_back(bytes.substr(at,length));at+=length;
        if(length){
            FT_Face raw=nullptr;
            const auto &entry=bank->back();
            if(FT_New_Memory_Face(library,reinterpret_cast<const FT_Byte*>(entry.data()),FT_Long(length),0,&raw))return false;
            std::unique_ptr<std::remove_pointer<FT_Face>::type,decltype(&FT_Done_Face)> face(raw,FT_Done_Face);
            // An external attachment cannot be reconstructed from these bytes.
            if(!face->charmap || !face->size)return false;
        }
    }
    if(at!=bytes.size())return false;
    result.swap(bank);
    return true;
}

bool CPrinter::restoreFutureFonts(const std::string &bytes,bool apply) {
    std::shared_ptr<std::vector<std::string>> bank;
    if(!StagePrinterFutureFonts(bytes,FTlib,bank))return false;
    if(apply)checkpointFutureFontBank.swap(bank);
    return true;
}

void CPrinter::updateFont()
{
	if (curFont != NULL) {
		FT_Done_Face(curFont);
		curFont = NULL;
	}
    // Release memory-face backing only after its last native consumer is gone.
    checkpointFontBytes.reset();

    if(checkpointFutureFontBank){
        unsigned family=0;
        switch(LQtypeFace){
            case sansserif:family=1;break;case courier:family=2;break;
            case script:family=3;break;case ocra:case ocrb:family=4;break;
            default:break;
        }
        unsigned index=2*family+unsigned(PrinterUsesDBCSFontFallback());
        bool selectedTTF=false;
#if defined(USE_TTF)
        if(TTF_using() && printfont && !(*checkpointFutureFontBank)[10].empty()){
            index=10;selectedTTF=true;
        }
#endif
        const auto &entry=(*checkpointFutureFontBank)[index];
        if(!entry.empty()){
            auto backing=std::make_shared<std::vector<unsigned char>>(entry.begin(),entry.end());
            if(!FT_New_Memory_Face(FTlib,backing->data(),FT_Long(backing->size()),0,&curFont)){
                checkpointFontBytes.swap(backing);
                if(selectedTTF)for(int i=0;i<curFont->num_charmaps;++i){
                    auto map=curFont->charmaps[i];
                    if((map->platform_id==3 && (map->encoding_id==1 || map->encoding_id==0)) ||
                       (map->platform_id==2 && map->encoding_id==1) || map->platform_id==0){
                        FT_Set_Charmap(curFont,map);break;
                    }
                }
            }
        }
    }else{
#if defined(USE_TTF)
    if (TTF_using()&&printfont) curFont = GetTTFFace(FTlib,checkpointFontBytes);
    if (curFont == NULL)
#endif
    {

        curFont=ResolvePrinterFont(FTlib,LQtypeFace);
    }

    }

    // Both ordinary and fallback resolution can fail. No native size/transform
    // operation is valid without a face; leave the existing no-font input path.
    if(!curFont)return;

	double horizPoints = 10.5;
	double vertPoints = 10.5;

	if (!multipoint)
    {
		actcpi = cpi;
/*
		switch(style & (STYLE_CONDENSED|STYLE_PROP)) {
			case STYLE_CONDENSED: // only condensed
				if (cpi == 10.0) {
					actcpi = 17.14;
					horizPoints *= 10.0/17.14;
				} else if(cpi == 12.0) {
					actcpi = 20.0;
					horizPoints *= 10.0/20.0;
					vertPoints *= 10.0/12.0;
				} else {
					// ignored
				}
				break;
			case STYLE_PROP|STYLE_CONDENSED:
				horizPoints /= 2.0;
				break;
			case 0: // neither
			case STYLE_PROP: // only proportional
				horizPoints *= 10.0/cpi;
				vertPoints *= 10.0/cpi;
				break;
		}
*/
		if (!(style & STYLE_CONDENSED))
        {
			horizPoints *= 10.0 / cpi;
			vertPoints *= 10.0 / cpi;
		}

		if (!(style & STYLE_PROP))
        {
			if ((cpi == 10.0) && (style & STYLE_CONDENSED))
            {
				actcpi = 17.14;
				horizPoints *= 10.0 / 17.14;
			}
			if ((cpi == 12.0) && (style & STYLE_CONDENSED))
            {
				actcpi = 20.0;
				horizPoints *= 10.0 / 20.0;
				vertPoints *= 10.0 / 12.0;
			}	
		} else if (style & STYLE_CONDENSED) horizPoints /= 2.0;


		if ((style & STYLE_DOUBLEWIDTH) || (style & STYLE_DOUBLEWIDTHONELINE))
        {
			actcpi /= 2.0;
			horizPoints *= 2.0;
		}

		if (style & STYLE_DOUBLEHEIGHT)	vertPoints *= 2.0;
	}
    else
    {
        // multipoint true
		actcpi = multicpi;
		horizPoints = vertPoints = multiPointSize;
	}

	if ((style & STYLE_SUPERSCRIPT) || (style & STYLE_SUBSCRIPT)) {
		horizPoints *= 2.0/3.0;
		vertPoints *= 2.0/3.0;
		actcpi /= 2.0/3.0;
	}

	FT_Set_Char_Size(curFont, (uint16_t)horizPoints*64, (uint16_t)vertPoints*64, dpi, dpi);
	
	if (style & STYLE_ITALICS || charTables[curCharTable] == 0)
	{
		FT_Matrix  matrix;
		matrix.xx = 0x10000L;
		matrix.xy = (FT_Fixed)(0.20 * 0x10000L);
		matrix.yx = 0;
		matrix.yy = 0x10000L;
		FT_Set_Transform(curFont, &matrix, nullptr);
	}
}

bool CPrinter::processCommandChar(uint8_t ch)
{
    if(ESCCmd == ESC_SKIP_VARIABLE && variableLength != 0)
    {
        ++variableCount;

        if(variableCount < variableLength)
            return true;

        // End of variable-length command reached
        ESCCmd = 0;
        neededParam = 0;
        numParam = 0;
        variableLength = 0;
        variableCount = 0;
        return true;
    }

    if (ESCSeen || FSSeen)
	{
		ESCCmd = ch;
		if(FSSeen) ESCCmd |= FS_COMMAND;
		ESCSeen = FSSeen = false;
		numParam = 0;
        neededParam = 0;

		switch (ESCCmd) {
		    case 0x02: // Undocumented
		    case 0x0a: // Reverse line feed											(ESC LF)
		    case 0x0c: // Return to top of current page								(ESC FF)
		    case 0x0e: // Select double-width printing (one line)					(ESC SO)		
		    case 0x0f: // Select condensed printing									(ESC SI)
		    case 0x23: // Cancel MSB control										(ESC #)
		    case 0x30: // Select 1/8-inch line spacing								(ESC 0)
		    case 0x31: // Select 7/60-inch line spacing								(ESC 1)
		    case 0x32: // Select 1/6-inch line spacing								(ESC 2)
		    case 0x34: // Select italic font										(ESC 4)
		    case 0x35: // Cancel italic font										(ESC 5)
		    case 0x36: // Enable printing of upper control codes					(ESC 6)
		    case 0x37: // Enable upper control codes								(ESC 7)
		    case 0x38: // Disable paper-out detector								(ESC 8)
		    case 0x39: // Enable paper-out detector									(ESC 9)
		    case 0x3c: // Unidirectional mode (one line)							(ESC <)
		    case 0x3d: // Set MSB to 0												(ESC =)
		    case 0x3e: // Set MSB to 1												(ESC >)
		    case 0x40: // Initialize printer										(ESC @)
		    case 0x45: // Select bold font											(ESC E)
		    case 0x46: // Cancel bold font											(ESC F)
		    case 0x47: // Select double-strike printing								(ESC G)
		    case 0x48: // Cancel double-strike printing								(ESC H)
		    case 0x4d: // Select 10.5-point, 12-cpi									(ESC M)
		    case 0x4f: // Cancel bottom margin [conflict]							(ESC O)
		    case 0x50: // Select 10.5-point, 10-cpi									(ESC P)
		    case 0x54: // Cancel superscript/subscript printing						(ESC T)
		    case 0x5e: // Enable printing of all character codes on next character	(ESC ^)
		    case 0x67: // Select 10.5-point, 15-cpi									(ESC g)

		    case 0x834: // Select italic font								(FS 4)	(= ESC 4)
		    case 0x835: // Cancel italic font								(FS 5)	(= ESC 5)
		    case 0x846: // Select forward feed mode							(FS F)
		    case 0x852: // Select reverse feed mode							(FS R)
			    neededParam = 0;
			    break;
		    case 0x19: // Control paper loading/ejecting							(ESC EM)
		    case 0x20: // Set intercharacter space									(ESC SP)
		    case 0x21: // Master select												(ESC !)
		    case 0x2b: // Set n/360-inch line spacing								(ESC +)
		    case 0x2d: // Turn underline on/off										(ESC -)
		    case 0x2f: // Select vertical tab channel								(ESC /)
		    case 0x33: // Set n/180-inch line spacing								(ESC 3)
		    case 0x41: // Set n/60-inch line spacing								(ESC A)
		    case 0x43: // Set page length in lines									(ESC C)
		    case 0x49: // Select character type and print pitch						(ESC I)
		    case 0x4a: // Advance print position vertically							(ESC J)
		    case 0x4e: // Set bottom margin											(ESC N)
		    case 0x51: // Set right margin											(ESC Q)
		    case 0x52: // Select an international character set						(ESC R)
		    case 0x53: // Select superscript/subscript printing						(ESC S)
		    case 0x55: // Turn unidirectional mode on/off							(ESC U)
		    //case 0x56: // Repeat data												(ESC V)
		    case 0x57: // Turn double-width printing on/off							(ESC W)
		    case 0x61: // Select justification										(ESC a)
		    case 0x66: // Absolute horizontal tab in columns [conflict]				(ESC f)
		    case 0x68: // Select double or quadruple size							(ESC h)
		    case 0x69: // Immediate print											(ESC i)
		    case 0x6a: // Reverse paper feed										(ESC j)
		    case 0x6b: // Select typeface											(ESC k)
		    case 0x6c: // Set left margin											(ESC 1)
		    case 0x70: // Turn proportional mode on/off								(ESC p)
		    case 0x72: // Select printing color										(ESC r)
		    case 0x73: // Low-speed mode on/off										(ESC s)
		    case 0x74: // Select character table									(ESC t)
		    case 0x77: // Turn double-height printing on/off						(ESC w)
		    case 0x78: // Select LQ or draft										(ESC x)
		    case 0x7e: // Select/Deselect slash zero								(ESC ~)

		    case 0x832: // Select 1/6-inch line spacing						(FS 2)	(= ESC 2)
		    case 0x833: // Set n/360-inch line spacing						(FS 3)	(= ESC +)
		    case 0x841: // Set n/60-inch line spacing						(FS A)	(= ESC A)
		    case 0x843:	// Select LQ type style								(FS C)	(= ESC k)
		    case 0x845: // Select character width							(FS E)
		    case 0x849: // Select character table							(FS I)	(= ESC t)
		    case 0x853: // Select High Speed/High Density elite pitch		(FS S)
		    case 0x856: // Turn double-height printing on/off				(FS V)	(= ESC w)
			    neededParam = 1;
			    break;
		    case 0x24: // Set absolute horizontal print position					(ESC $)
		    case 0x3f: // Reassign bit-image mode									(ESC ?)
		    case 0x4b: // Select 60-dpi graphics									(ESC K)
		    case 0x4c: // Select 120-dpi graphics									(ESC L)
		    case 0x59: // Select 120-dpi, double-speed graphics						(ESC Y)
		    case 0x5a: // Select 240-dpi graphics									(ESC Z)
		    case 0x5c: // Set relative horizontal print position					(ESC \)
		    case 0x63: // Set horizontal motion index (HMI)	[conflict]				(ESC c)
		    case 0x65: // Set vertical tab stops every n lines						(ESC e)
		    case 0x85a: // Print 24-bit hex-density graphics						(FS Z)
			    neededParam = 2;
			    break;
		    case 0x2a: // Select bit image											(ESC *)
		    case 0x58: // Select font by pitch and point [conflict]					(ESC X)
			    neededParam = 3;
			    break;
		    case 0x5b: // Select character height, width, line spacing
			    neededParam = 7;
			    break;
		    case 0x62: // Set vertical tabs in VFU channels							(ESC b) 
		    case 0x42: // Set vertical tabs											(ESC B)
			    numVertTabs = 0;
			    return true;
		    case 0x44: // Set horizontal tabs										(ESC D)
			    numHorizTabs = 0;
			    return true;
		    case 0x25: // Select user-defined set									(ESC %)
		    case 0x26: // Define user-defined characters							(ESC &)
		    case 0x3a: // Copy ROM to RAM											(ESC :)
			    LOG(LOG_MISC,LOG_ERROR)("User-defined characters not supported!");
			    return true;
		    case 0x28: // Two bytes sequence
			    return true;
		    default:
			    LOG_MSG("PRINTER: Unknown command %s (%02Xh) %c , unable to skip parameters.",
				    (ESCCmd & FS_COMMAND)?"FS":"ESC",ESCCmd, ESCCmd);
			
			    neededParam = 0;
			    ESCCmd = 0;
			    return true;
		}

		if (neededParam > 0)
			return true;
	}

	// Two bytes sequence
	if (ESCCmd == '(')
	{
		ESCCmd = ESC_PAREN_COMMAND | ch;

		switch (ESCCmd)
		{
		    case 0x242: // Bar code setup and print (ESC (B)
		    case 0x25e: // Print data as characters (ESC (^)
			    neededParam = 2;
			    break;
		    case 0x255: // Set unit (ESC (U)
			    neededParam = 3;
			    break;
		    case 0x243: // Set page length in defined unit (ESC (C)
		    case 0x256: // Set absolute vertical print position (ESC (V)
		    case 0x276: // Set relative vertical print position (ESC (v)
			    neededParam = 4;
			    break;
		    case 0x274: // Assign character table (ESC (t)
		    case 0x22d: // Select line/score (ESC (-)
			    neededParam = 5;
			    break;
		    case 0x263: // Set page format (ESC (c)
			    neededParam = 6;
			    break;

            default:
			    // ESC ( commands are always followed by a "number of parameters" word parameter
			    //LOG(LOG_MISC,LOG_ERROR)
				    LOG_MSG("PRINTER: Skipping unsupported command ESC ( %c (%02X).", ESCCmd, ESCCmd);
			    neededParam = 2;
			    ESCCmd = ESC_SKIP_VARIABLE;
			    return true;
		}

		if (neededParam > 0)
			return true;
	}

	// Ignore VFU channel setting
	if (ESCCmd == 0x62)
    {
		ESCCmd = 0x42;
		return true;
	}

	// Collect vertical tabs
	if (ESCCmd == 0x42)
    {
		if (ch == 0 || (numVertTabs > 0 && verttabs[numVertTabs-1] > (double)ch * lineSpacing)) // Done
			ESCCmd = 0;
		else
			if (numVertTabs < 16)
				verttabs[numVertTabs++] = (double)ch * lineSpacing;
	}

	// Collect horizontal tabs
	if (ESCCmd == 0x44) 
	{
		if (ch == 0 || (numHorizTabs > 0 && horiztabs[numHorizTabs-1] > (double)ch * (1 / (double)cpi))) // Done
			ESCCmd = 0;
		else
			if (numHorizTabs < 32)
				horiztabs[numHorizTabs++] = (double)ch*(1 / (double)cpi);
	}

	if (numParam < neededParam)
	{
		params[numParam++] = ch;

		if (numParam < neededParam)
			return true;
	}

	if (ESCCmd != 0)
	{
		switch (ESCCmd)
		{
		    case 0x02: // Undocumented
			    // Ignore
			    break;
		    case 0x0e: // Select double-width printing (one line) (ESC SO)		
			    if (!multipoint)
			    {
				    hmi = -1;
				    style |= STYLE_DOUBLEWIDTHONELINE;
				    updateFont();
			    }
			    break;
		    case 0x0f: // Select condensed printing (ESC SI)
			    if (!multipoint && (cpi != 15.0))
                {
				    hmi = -1;
				    style |= STYLE_CONDENSED;
				    updateFont();
			    }
			    break;
		    case 0x19: // Control paper loading/ejecting (ESC EM)
			    // We are not really loading paper, so most commands can be ignored
			    if (params[0] == 'R')
				    newPage(true, false); // TODO resetx?
			    break;
		    case 0x20: // Set intercharacter space (ESC SP)
			    if (!multipoint)
			    {
				    extraIntraSpace = (double)params[0] / (printQuality == QUALITY_DRAFT ? 120 : 180);
				    hmi = -1;
				    updateFont();
			    }
			    break;
		    case 0x21: // Master select (ESC !)
			    cpi = params[0] & 0x01 ? 12:10;

			    // Reset first seven bits
			    style &= 0xFF80;
			    if (params[0] & 0x02)
				    style |= STYLE_PROP;
			    if (params[0] & 0x04)
 				    style |= STYLE_CONDENSED;
			    if (params[0] & 0x08)
 				    style |= STYLE_BOLD;
			    if (params[0] & 0x10)
 				    style |= STYLE_DOUBLESTRIKE;
			    if (params[0] & 0x20)
 				    style |= STYLE_DOUBLEWIDTH;
			    if (params[0] & 0x40)
 				    style |= STYLE_ITALICS;
			    if (params[0] & 0x80)
			    {
				    score = SCORE_SINGLE;
 				    style |= STYLE_UNDERLINE;
			    }

			    hmi = -1;
			    multipoint = false;
			    updateFont();
			    break;
		    case 0x23: // Cancel MSB control (ESC #)
			    msb = 255;
			    break;
		    case 0x24: // Set absolute horizontal print position (ESC $)
			    {
				    double unitSize = definedUnit;
				    if (unitSize < 0)
					    unitSize = (double)60.0;

				    double newX = leftMargin + ((double)PARAM16(0) / unitSize);
				    if (newX <= rightMargin)
					    curX = newX;
			    }
			    break;
		    case 0x85a: // Print 24-bit hex-density graphics (FS Z)
			    setupBitImage(40, PARAM16(0));
			    break;
		    case 0x2a: // Select bit image (ESC *)
			    setupBitImage(params[0], PARAM16(1));
			    break;
		    case 0x2b: // Set n/360-inch line spacing (ESC +)
		    case 0x833: // Set n/360-inch line spacing (FS 3)
			    lineSpacing = (double)params[0] / 360;
			    break;
		    case 0x2d: // Turn underline on/off (ESC -)
			    if (params[0] == 0 || params[0] == 48)
				    style &= ~STYLE_UNDERLINE;
			    if (params[0] == 1 || params[0] == 49)
			    {
				    style |= STYLE_UNDERLINE;
				    score = SCORE_SINGLE;
			    }
			    updateFont();
			    break;
		    case 0x2f: // Select vertical tab channel (ESC /)
			    // Ignore
			    break;
		    case 0x30: // Select 1/8-inch line spacing (ESC 0)
			    lineSpacing = (double)1 / 8;
			    break;
		    case 0x32: // Select 1/6-inch line spacing (ESC 2)
			    lineSpacing = (double)1 / 6;
			    break;
		    case 0x33: // Set n/180-inch line spacing (ESC 3)
			    lineSpacing = (double)params[0] / 180;
			    break;
		    case 0x34: // Select italic font (ESC 4)
			    style |= STYLE_ITALICS;
			    updateFont();
			    break;
		    case 0x35: // Cancel italic font (ESC 5)
			    style &= ~STYLE_ITALICS;
			    updateFont();
			    break;
		    case 0x36: // Enable printing of upper control codes (ESC 6)
			    printUpperContr = true;
			    break;
		    case 0x37: // Enable upper control codes (ESC 7)
			    printUpperContr = false;
			    break;
		    case 0x3c: // Unidirectional mode (one line) (ESC <)
			    // We don't have a print head, so just ignore this
			    break;
		    case 0x3d: // Set MSB to 0 (ESC =)
			    msb = 0;
			    break;
		    case 0x3e: // Set MSB to 1 (ESC >)
			    msb = 1;
			    break;
		    case 0x3f: // Reassign bit-image mode (ESC ?)
			    if (params[0] == 75)
				    densk = params[1];
			    if (params[0] == 76)
				    densl = params[1];
			    if (params[0] == 89)
				    densy = params[1];
			    if (params[0] == 90)
				    densz = params[1];
			    break;
		    case 0x40: // Initialize printer (ESC @)
			    resetPrinter();
			    break;
		    case 0x41: // Set n/60-inch line spacing
		    case 0x841:
			    lineSpacing = (double)params[0] / 60;
			    break;
		    case 0x43: // Set page length in lines (ESC C)
			    if (params[0] != 0)
				    pageHeight = bottomMargin = (double)params[0] * lineSpacing;
			    else // == 0 => Set page length in inches
			    {
				    neededParam = 1;
				    numParam = 0;
				    ESCCmd = 0x100;
				    return true;
			    }
			    break;
		    case 0x45: // Select bold font (ESC E)
			    style |= STYLE_BOLD;
			    updateFont();
			    break;
		    case 0x46: // Cancel bold font (ESC F)
			    style &= ~STYLE_BOLD;
			    updateFont();
			    break;
		    case 0x47: // Select double-strike printing (ESC G)
			    style |= STYLE_DOUBLESTRIKE;
			    break;
		    case 0x48: // Cancel double-strike printing (ESC H)
			    style &= ~STYLE_DOUBLESTRIKE;
			    break;
		    case 0x4a: // Advance print position vertically (ESC J n)
			    curY += (double)((double)params[0] / 180);
			    if (curY > bottomMargin)
				    newPage(true, false);
			    break;
		    case 0x4b: // Select 60-dpi graphics (ESC K)
			    setupBitImage(densk, PARAM16(0));
			    break;
		    case 0x4c: // Select 120-dpi graphics (ESC L)
			    setupBitImage(densl, PARAM16(0));
			    break;
		    case 0x4d: // Select 10.5-point, 12-cpi (ESC M)
			    cpi = 12;
			    hmi = -1;
			    multipoint = false;
			    updateFont();
			    break;
		    case 0x4e: // Set bottom margin (ESC N)
			    topMargin = 0.0;
			    bottomMargin = (double)params[0] * lineSpacing; 
			    break;
		    case 0x4f: // Cancel bottom (and top) margin
			    topMargin = 0.0;
			    bottomMargin = pageHeight;
			    break;
		    case 0x50: // Select 10.5-point, 10-cpi (ESC P)
			    cpi = 10;
			    hmi = -1;
			    multipoint = false;
			    updateFont();
			    break;
		    case 0x51: // Set right margin
			    rightMargin = (double)(params[0] - 1.0) / (double)cpi;
			    break;
		    case 0x52: // Select an international character set (ESC R)
			    if (params[0] <= 13 || params[0] == 64)
			    {
				    if (params[0] == 64)
					    params[0] = 14;

				    curMap[0x23] = intCharSets[params[0]][0];
				    curMap[0x24] = intCharSets[params[0]][1];
				    curMap[0x40] = intCharSets[params[0]][2];
				    curMap[0x5b] = intCharSets[params[0]][3];
				    curMap[0x5c] = intCharSets[params[0]][4];
				    curMap[0x5d] = intCharSets[params[0]][5];
				    curMap[0x5e] = intCharSets[params[0]][6];
				    curMap[0x60] = intCharSets[params[0]][7];
				    curMap[0x7b] = intCharSets[params[0]][8];
				    curMap[0x7c] = intCharSets[params[0]][9];
				    curMap[0x7d] = intCharSets[params[0]][10];
				    curMap[0x7e] = intCharSets[params[0]][11];
			    }
			    break;
		    case 0x53: // Select superscript/subscript printing (ESC S)
			    if (params[0] == 0 || params[0] == 48)
				    style |= STYLE_SUBSCRIPT;
			    if (params[0] == 1 || params[0] == 49)
				    style |= STYLE_SUPERSCRIPT;
			    updateFont();
			    break;
		    case 0x54: // Cancel superscript/subscript printing (ESC T)
			    style &= 0xFFFF - STYLE_SUPERSCRIPT - STYLE_SUBSCRIPT;
			    updateFont();
			    break;
		    case 0x55: // Turn unidirectional mode on/off (ESC U)
			    // We don't have a print head, so just ignore this
			    break;
		    case 0x57: // Turn double-width printing on/off (ESC W)
			    if (!multipoint)
			    {
				    hmi = -1;
				    if (params[0] == 0 || params[0] == 48)
					    style &= ~STYLE_DOUBLEWIDTH;
				    if (params[0] == 1 || params[0] == 49)
					    style |= STYLE_DOUBLEWIDTH;
				    updateFont();
			    }
			    break;
		    case 0x58: // Select font by pitch and point (ESC X)
			    multipoint = true;
			    // Copy currently non-multipoint CPI if no value was set so far
			    if (multicpi == 0)
				    multicpi = cpi;
			    if (params[0] > 0)  // Set CPI
			    {
				    if (params[0] == 1) // Proportional spacing
					    style |= STYLE_PROP;
				    else if (params[0] >= 5)
					    multicpi = (double)360 / (double)params[0];
			    }
			    if (multiPointSize == 0)
				    multiPointSize = (double)10.5;
			    if (PARAM16(1) > 0) // Set points
				    multiPointSize = ((double)PARAM16(1)) / 2;			
			    updateFont();
			    break;
		    case 0x59: // Select 120-dpi, double-speed graphics (ESC Y)
			    setupBitImage(densy, PARAM16(0));
			    break;
		    case 0x5a: // Select 240-dpi graphics (ESC Z)
			    setupBitImage(densz, PARAM16(0));
			    break;
		    case 0x5c: // Set relative horizontal print position (ESC \)
			    {
				    int16_t toMove = PARAM16(0);
				    double unitSize = definedUnit;
				    if (unitSize < 0)
					    unitSize = (double)(printQuality == QUALITY_DRAFT ? 120.0 : 180.0);
				    curX += (double)((double)toMove / unitSize);
			    }
			    break;
		    case 0x61: // Select justification (ESC a)
			    // Ignore
			    break;
		    case 0x63: // Set horizontal motion index (HMI) (ESC c)
			    hmi = (double)PARAM16(0) / (double)360.0;
			    extraIntraSpace = 0.0;
			    break;
		    case 0x67: // Select 10.5-point, 15-cpi (ESC g)
			    cpi = 15;
			    hmi = -1;
			    multipoint = false;
			    updateFont();
			    break;
		    case 0x846: // Select forward feed mode (FS F) - set reverse not implemented yet
			    if (lineSpacing < 0) lineSpacing *= -1;
			    break;
		    case 0x6a: // Reverse paper feed (ESC j)
			    {
				    double reverse = (double)PARAM16(0) / (double)216.0;
				    reverse = curY - reverse;
				    if (reverse < leftMargin)
                        curY = leftMargin;
				    else
                        curY = reverse;
				    break;
			    }
		    case 0x6b: // Select typeface (ESC k)
			    if (params[0] <= 11 || params[0] == 30 || params[0] == 31) 
				    LQtypeFace = (Typeface)params[0];
			    updateFont();
			    break;
		    case 0x6c: // Set left margin (ESC l)
			    leftMargin =  (double)(params[0] - 1.0) / (double)cpi;
			    if (curX < leftMargin)
				    curX = leftMargin;
			    break;
		    case 0x70: // Turn proportional mode on/off (ESC p)
			    if (params[0] == 0 || params[0] == 48)
				    style &= (0xffff - STYLE_PROP);
			    if (params[0] == 1 || params[0] == 49)
			    {
				    style |= STYLE_PROP;
				    printQuality = QUALITY_LQ;
			    }
			    multipoint = false;
			    hmi = -1;
			    updateFont();
			    break;
		    case 0x72: // Select printing color (ESC r)
			    if (params[0] == 0 || params[0] > 6)
                    color = COLOR_BLACK;
			    else
                    color = params[0] << 5;       
			    break;
		    case 0x73: // Select low-speed mode (ESC s)
			    // Ignore
			    break;
		    case 0x74: // Select character table (ESC t)
		    case 0x849: // Select character table (FS I)
			    if (params[0] < 4)
				    curCharTable = params[0];
			    if (params[0] >= 48 && params[0] <= 51)
				    curCharTable = params[0] - 48;
			    selectCodepage(charTables[curCharTable]);
			    updateFont();
			    break;
		    case 0x77: // Turn double-height printing on/off (ESC w)
			    if (!multipoint)
			    {
				    if (params[0] == 0 || params[0] == 48)
					    style &= ~STYLE_DOUBLEHEIGHT;
				    if (params[0] == 1 || params[0] == 49)
					    style |= STYLE_DOUBLEHEIGHT;
				    updateFont();
			    }
			    break;
		    case 0x78: // Select LQ or draft (ESC x)
			    if (params[0] == 0 || params[0] == 48) {
				    printQuality = QUALITY_DRAFT;
				    style |= STYLE_CONDENSED;
			    }
			    if (params[0] == 1 || params[0] == 49) {
				    printQuality = QUALITY_LQ;
				    style &= ~STYLE_CONDENSED;
			    }
			    hmi = -1;
			    updateFont();
			    break;
		    case 0x100: // Set page length in inches (ESC C NUL)
			    pageHeight = (double)params[0];
			    bottomMargin = pageHeight;
			    topMargin = 0.0;
			    break;
            /**
            case 0x101: // Skip unsupported ESC ( command
			    neededParam = PARAM16(0);
			    numParam = 0;
			    break;
            */
		    case 0x274: // Assign character table (ESC (t)
			    if (params[2] < 4 && params[3] < 15)
			    {
				    charTables[params[2]] = codepages[params[3]];
				    //LOG_MSG("curr table: %d, p2: %d, p3: %d",curCharTable,params[2],params[3]);
				    if (params[2] == curCharTable)
					    selectCodepage(charTables[curCharTable]);
			    }
			    break;
		    case 0x22d: // Select line/score (ESC (-) 
			    style &= ~(STYLE_UNDERLINE | STYLE_STRIKETHROUGH | STYLE_OVERSCORE);
			    score = params[4];
			    if (score)
			    {
				    if (params[3] == 1)
					    style |= STYLE_UNDERLINE;
				    if (params[3] == 2)
					    style |= STYLE_STRIKETHROUGH;
				    if (params[3] == 3)
					    style |= STYLE_OVERSCORE;
			    }
			    updateFont();
			    break;
		    case 0x242: // Bar code setup and print (ESC (B)
			    LOG(LOG_MISC,LOG_ERROR)("PRINTER: Bardcode printing not supported");
			    // Find out how many bytes to skip
                variableLength = PARAM16(0);
                variableCount = 0;
                neededParam = 0;
                numParam = 0;
                ESCCmd = ESC_SKIP_VARIABLE;
                return true; // Force exit immediately to engage the variable parser state machine loop cleanly
		    case 0x243: // Set page length in defined unit (ESC (C)
			    if (params[0] != 0 && definedUnit > 0)
			    {
				    pageHeight = bottomMargin = ((double)PARAM16(2)) * definedUnit;
				    topMargin = 0.0;
			    }
			    break;
		    case 0x255: // Set unit (ESC (U)
			    definedUnit = (double)params[2] / (double)3600;
			    break;
		    case 0x256: // Set absolute vertical print position (ESC (V)
			    {
				    double unitSize = definedUnit;
				    if (unitSize < 0)
					    unitSize = (double)360.0;
				    double newPos = topMargin + (((double)PARAM16(2)) * unitSize);
				    if (newPos > bottomMargin)
					    newPage(true, false);
				    else
					    curY = newPos;
			    }
			    break;
		    case 0x25e: // Print data as characters (ESC (^)
			    numPrintAsChar = PARAM16(0);
			    break;
		    case 0x263: // Set page format (ESC (c)
			    if (definedUnit > 0)
			    {
				    double newTop, newBottom;
				    newTop = ((double)PARAM16(2)) * definedUnit;
				    newBottom = ((double)PARAM16(4)) * definedUnit;
				    if(newTop >= newBottom) break;
				    if(newTop < pageHeight) topMargin = newTop;
				    if(newBottom < pageHeight) bottomMargin = newBottom;
				    if(topMargin > curY) curY = topMargin;
				    //LOG_MSG("du %d, p1 %d, p2 %d, newtop %f, newbott %f, nt %f, nb %f, ph %f",
				    //	(Bitu)definedUnit,PARAM16(2),PARAM16(4),topMargin,bottomMargin,
				    //	newTop,newBottom,pageHeight);
			    }
			    break;
		    case 0x276: // Set relative vertical print position (ESC (v)
			    {
				    double unitSize = definedUnit;
				    if (unitSize < 0)
					    unitSize = (double)360.0;
				    double newPos = curY + ((double)((int16_t)PARAM16(2)) * unitSize);
				    if (newPos > topMargin)
				    {
					    if (newPos > bottomMargin)
						    newPage(true, false);
					    else
						    curY = newPos;	
				    }
			    }
			    break;
		    default:
			    if (ESCCmd < 0x100)
				    //LOG(LOG_MISC,LOG_WARN)
				    LOG_MSG("PRINTER: Skipped unsupported command ESC %c (%02X)", ESCCmd, ESCCmd);
			    else
				    //LOG(LOG_MISC,LOG_WARN)
				    LOG_MSG("PRINTER: Skipped unsupported command ESC ( %c (%02X)", ESCCmd-0x200, ESCCmd-0x200);
		}

		ESCCmd = 0;
		return true;
	}

	switch (ch)
	{
	    case 0x00:  // NUL is ignored by the printer
		    return true;
	    case 0x07:  // Beeper (BEL)
		    // BEEEP!
		    return true;
	    case 0x08:	// Backspace (BS)
		    {
			    double newX = curX - (1/(double)actcpi);
			    if (hmi > 0)
				    newX = curX - hmi;
			    if (newX >= leftMargin)
				    curX = newX;
		    }
		    return true;
	    case 0x09:	// Tab horizontally (HT)
		    {
			    // Find tab right to current pos
			    double moveTo = -1;
			    for (uint8_t i = 0; i < numHorizTabs; i++)
				    if (horiztabs[i] > curX)
					    moveTo = horiztabs[i];
			    // Nothing found => Ignore
			    if (moveTo > 0 && moveTo < rightMargin)
				    curX = moveTo;
		    }
		    return true;
	    case 0x0b:	// Tab vertically (VT)
		    if (numVertTabs == 0) // All tabs cancelled => Act like CR
			    curX = leftMargin;
		    else if (numVertTabs == 255) // No tabs set since reset => Act like LF
		    {
			    curX = leftMargin;
			    curY += lineSpacing;
			    if (curY > bottomMargin)
				    newPage(true, false);
		    }
		    else
		    {
			    // Find tab below current pos
			    double moveTo = -1;
			    for (uint8_t i = 0; i < numVertTabs; i++)
				    if (verttabs[i] > curY)
					    moveTo = verttabs[i];

			    // Nothing found => Act like FF
			    if (moveTo > bottomMargin || moveTo < 0)
				    newPage(true, false);
			    else
				    curY = moveTo;
		    }
		    if (style & STYLE_DOUBLEWIDTHONELINE)
		    {
			    style &= 0xFFFF - STYLE_DOUBLEWIDTHONELINE;
			    updateFont();
		    }
		    return true;
	    case 0x0c:		// Form feed (FF)
		    if (style & STYLE_DOUBLEWIDTHONELINE)
		    {
			    style &= 0xFFFF - STYLE_DOUBLEWIDTHONELINE;
			    updateFont();
		    }
		    newPage(true, true);
		    return true;
	    case 0x0d:		// Carriage Return (CR)
		    curX = leftMargin;
		    if (!autoFeed)
			    return true;
	    case 0x0a:		// Line feed
		    if (style & STYLE_DOUBLEWIDTHONELINE)
		    {
			    style &= 0xFFFF - STYLE_DOUBLEWIDTHONELINE;
			    updateFont();
		    }
		    curX = leftMargin;
		    curY += lineSpacing;
		    //LOG_MSG("curY:%f, bottomMargin:%f",curY, bottomMargin);
		    if (curY > bottomMargin-0.0001) // goto the next page if curY is larger or slightly smaller than bottomMargin
			    newPage(true, false);
		    return true;
	    case 0x0e:		//Select double-width printing (one line) (SO)
		    if (!multipoint)
		    {
			    hmi = -1;
			    style |= STYLE_DOUBLEWIDTHONELINE;
			    updateFont();
		    }
		    return true;
	    case 0x0f:		// Select condensed printing (SI)
		    if (!multipoint && (cpi != 15.0))
            {
			    hmi = -1;
			    style |= STYLE_CONDENSED;
			    updateFont();
		    }
		    return true;
	    case 0x11:		// Select printer (DC1)
		    // Ignore
		    return true;
	    case 0x12:		// Cancel condensed printing (DC2)
		    hmi = -1;
		    style &= ~STYLE_CONDENSED;
		    updateFont();
		    return true;
	    case 0x13:		// Deselect printer (DC3)
		    // Ignore
		    return true;
	    case 0x14:		// Cancel double-width printing (one line) (DC4)
		    hmi = -1;
		    style &= ~STYLE_DOUBLEWIDTHONELINE;
		    updateFont();
		    return true;
	    case 0x18:		// Cancel line (CAN)
		    return true;
	    case 0x1b:		// ESC
		    ESCSeen = true;
		    return true;
	    case 0x1c:		// FS (IBM commands)
		    FSSeen = true;
		    return true;
	    default:
		    return false;
	}

	return false;
}

static void PRINTER_EventHandler(Bitu param);

void CPrinter::newPage(bool save, bool resetx)
{
    // Do not discard pending raster/cursor/timing state when native output
    // acquisition or file creation refuses the page.
    if(save && !outputPage())return;
	PIC_RemoveEvents(PRINTER_EventHandler);
	if (printer_timout)
        timeout_dirty=false;
	if (resetx)
        curX = leftMargin;
	curY = topMargin;

	SDL_Rect rect;
	rect.x = 0;
	rect.y = 0;
	rect.w = page->w;
	rect.h = page->h;
	SDL_FillRect(page, &rect, SDL_MapRGB(page->format, 255, 255, 255));

	/*for(int i = 0; i < 256; i++)
	{
        *((uint8_t*)page->pixels+i)=i;
	}*/
}

void CPrinter::printChar(uint8_t ch, int box)
{
    bool dbcs=false;
    uint8_t ll = 0;
    uint16_t dbchar = 0;

    // Are we currently printing a bit graphic?
    if(bitGraph.remBytes > 0) {
        printBitGraph(ch);
        return;
    }

    if ((printdbcs==1 || (printdbcs==-1 && (isJEGAEnabled() || IS_DOSV || ((TTF_using() || showdbcs)
#if defined(USE_TTF)
    && dbcs_sbcs
#endif
    )))) && box!=1 && (IS_PC98_ARCH || isDBCSCP())) {
        uint32_t tick = GetTicks();
        if (box!=0 && last3 && last2 && lastchar && lasttick && (tick-lasttick<50||tick-lasttick<printer_timout)) {
            if (ch>=176&&ch<=223
#if defined(USE_TTF)
            && autoboxdraw
#endif
            && CheckBoxDrawing(last3, last2, lastchar, ch)) {
                ll=lastchar;
                if (box3) {
                    lastchar=0;
                    printChar(last3, 1);
                    lastchar=last3;
                    printChar(last2, 1);
                    lastchar=last2;
                    printChar(lastchar, 1);
                }
                lastchar=ll;
                printChar(ch, 1);
                last3=last2;
                last2=ll;
                lastchar=ch;
                box2=box3=false;
                lastlead=false;
                lastbox=true;
                lasttick=GetTicks();
                return;
            } else {
                if (box3) {
                    lastlead=false;
                    ll=lastchar;
                    lastchar=0;
                    printChar(last3, 0);
                    lastchar=last3;
                    printChar(last2, 0);
                    lastchar=last2;
                    printChar(ll, 0);
                    lastchar=ll;
                    printChar(ch, 0);
                }
                box2=box3=false;
                last3=last2=0;
                lasttick=0;
                lastchar=0;
                return;
            }
        } else if (box!=0 && box2 && last2 && lastchar && lasttick && (tick-lasttick<50||tick-lasttick<printer_timout)) {
            if (ch>=176&&ch<=223
#if defined(USE_TTF)
            && autoboxdraw
#endif
                ) {
                box2=false;
                box3=true;
                last3=last2;
                last2=lastchar;
                lastchar=ch;
                lasttick=GetTicks();
                return;
            } else {
                lastlead=false;
                ll=lastchar;
                lastchar=0;
                printChar(last2, 0);
                lastchar=last2;
                printChar(ll, 0);
                lastchar=ll;
                box2=box3=false;
                lastlead=isKanji1(ch);
                if (lastlead) {
                    lastchar=ch;
                    lasttick=GetTicks();
                    return;
                } else
                    lasttick=0;
                last3=last2=0;
            }
        } else if (lastlead && ch>=0x40 && lastchar && lasttick && (tick-lasttick<50||tick-lasttick<printer_timout)) {
            if (box!=0&&lastchar>=176&&lastchar<=223&&ch>=176&&ch<=223
#if defined(USE_TTF)
            && autoboxdraw
#endif
            ) {
                box2=true;
                box3=false;
                last3=0;
                last2=lastchar;
                lastchar=ch;
                lasttick=GetTicks();
                return;
            }
            box2=box3=false;
            dbcs=true;
            lastlead=false;
            lasttick=0;
        } else if (lastlead && ch<0x40 && lastchar && lasttick) {
            if (box!=0) {
                box2=box3=false;
                last3=last2=0;
            }
            ll=lastchar;
            lastlead=false;
            lastchar=lasttick=0;
            printChar(ll, 1);
        } else {
            if (box!=0) box2=box3=false;
            lastlead=box==1?0:isKanji1(ch);
            if (lastlead) {
                lastchar=ch;
                lasttick=GetTicks();
                return;
            } else
                lasttick=0;
            if (box!=0) last3=last2=0;
        }
    }
    if (dbcs) {
        char text[3];
        uint16_t uname[4];
        text[0]=lastchar;
        text[1]=ch;
        text[2]=0;
        uname[0]=0;
        uname[1]=0;
        CodePageGuestToHostUTF16(uname,text);
        if (uname[0]!=0&&uname[1]==0)
            dbchar=uname[0];
    }
    lastchar=0;

	charRead = true;
	if (page == NULL) return;

	// Don't think that DOS programs uses this but well: Apply MSB if desired
	if (msb != 255) {
		if (msb == 0) ch &= 0x7F;
		if (msb == 1) ch |= 0x80;
	}

	// Print everything?
	if (numPrintAsChar > 0) numPrintAsChar--;
	else if (processCommandChar(ch)) return;

	// Do not print if no font is available
	if (!curFont) return;

	if(ch == 0x1) ch = 0x20;
	
	// Find the glyph for the char to render
    uint16_t printch = dbchar?dbchar:curMap[ch];
    if (!dbchar && dos.loaded_codepage == 932 && (
#if defined(USE_TTF)
        halfwidthkana ||
#endif
        isJEGAEnabled())) {
        if (ch>=0xA1&&ch<=0xDF) printch = cpMap_PC98[ch];
        else {
            std::map<int, int>::iterator it = lowboxdrawmap.find(ch);
            if (lowboxdrawmap.find(ch)!=lowboxdrawmap.end()) printch = charmap[0].map[it->second];
        }
    }
	FT_UInt index = FT_Get_Char_Index(curFont, printch);
	
    // Load and render the glyph.
    FT_Error error;

    error = FT_Load_Glyph(curFont, index, FT_LOAD_DEFAULT);
    if(error)
        return;

    error = FT_Render_Glyph(curFont->glyph, FT_RENDER_MODE_NORMAL);
    if(error)
        return;

    const FT_GlyphSlot slot = curFont->glyph;

    // Calculate drawing position using the font metrics.
    const uint16_t penX = static_cast<uint16_t>(
        PIXX + slot->bitmap_left);

    uint16_t penY = static_cast<uint16_t>(
        PIXY -
        slot->bitmap_top +
        (curFont->size->metrics.ascender >> 6));

    if(style & STYLE_SUBSCRIPT)
        penY += slot->bitmap.rows / 2;

    // Copy bitmap into page.
    SDL_LockSurface(page);

    blitGlyph(slot->bitmap, penX, penY, false);
    blitGlyph(slot->bitmap, penX + 1, penY, true);

    // Double-strike.
    if(style & STYLE_DOUBLESTRIKE)
    {
        blitGlyph(slot->bitmap, penX, penY + 1, true);
        blitGlyph(slot->bitmap, penX + 1, penY + 1, true);
    }

    // Bold.
    if(style & STYLE_BOLD)
    {
        blitGlyph(slot->bitmap, penX + 1, penY, true);
        blitGlyph(slot->bitmap, penX + 2, penY, true);
        blitGlyph(slot->bitmap, penX + 3, penY, true);
    }

    SDL_UnlockSurface(page);

    // For line printing.
    const uint16_t lineStart = static_cast<uint16_t>(PIXX);

    // Advance the cursor.
    double x_advance;

    if(style & STYLE_PROP)
    {
        // Proportional printing uses the font advance.
        x_advance = static_cast<double>(slot->advance.x) /
            static_cast<double>(dpi * 64);
    }
    else
    {
        // Fixed-pitch printing uses the printer cell width.
        if(hmi < 0)
        {
            x_advance = dbcs ?
                (2.0 / static_cast<double>(actcpi)) :
                (1.0 / static_cast<double>(actcpi));
        }
        else
        {
            x_advance = dbcs ?
                (hmi * 2.0) :
                hmi;
        }
    }

    x_advance += extraIntraSpace;
    curX += x_advance;

	// Draw lines if desired
	if ((score != SCORE_NONE) && (style & (STYLE_UNDERLINE|STYLE_STRIKETHROUGH|STYLE_OVERSCORE)))
	{
		// Find out where to put the line
		uint16_t lineY = (uint16_t)PIXY;
		double height = (curFont->size->metrics.height >> 6); // TODO height is fixed point madness...

		if (style & STYLE_UNDERLINE)
            lineY = (uint16_t)PIXY + (uint16_t)(height * 0.9);
		else if (style & STYLE_STRIKETHROUGH)
            lineY = (uint16_t)PIXY + (uint16_t)(height * 0.45);
		else if (style & STYLE_OVERSCORE)
			lineY = (uint16_t)PIXY - (uint16_t)(((score == SCORE_DOUBLE) || (score == SCORE_DOUBLEBROKEN)) ? 5 : 0);

		drawLine(lineStart, PIXX, lineY, score == SCORE_SINGLEBROKEN || score == SCORE_DOUBLEBROKEN);

		// draw second line if needed
		if ((score == SCORE_DOUBLE)||(score == SCORE_DOUBLEBROKEN))
			drawLine(lineStart, PIXX, lineY + 5, score == SCORE_SINGLEBROKEN || score == SCORE_DOUBLEBROKEN);
	}
	// If the next character would go beyond the right margin, line-wrap.
	if((curX + x_advance) > rightMargin)
    {
		curX = leftMargin;
		curY += lineSpacing;
		if (curY > bottomMargin - 0.0001) newPage(true, false);
	}
}

void CPrinter::blitGlyph(FT_Bitmap bitmap, uint16_t destx, uint16_t desty, bool add) {
	for (Bitu y = 0; y < bitmap.rows; y++)
    {
		for (Bitu x = 0; x < bitmap.width; x++)
        {
			// Read pixel from glyph bitmap
			uint8_t source = *(bitmap.buffer + x + y * bitmap.pitch);

			// Ignore background and don't go over the border
			if (source > 0 && (destx + x < (Bitu)page->w) && (desty + y < (Bitu)page->h))
            {
				uint8_t* target = (uint8_t*)page->pixels + (x + destx) + (y + desty) * page->pitch;
				source>>=3;
				
				if (add)
                {
					if (((*target) & 0x1f) + source > 31)
                        *target |= (color | 0x1f);
					else
                    {
						*target += source;
						*target |= color;
					}
				}
				else
                    *target = source|color;
			}
		}
	}
}

void CPrinter::drawLine(Bitu fromx, Bitu tox, Bitu y, bool broken)
{
	SDL_LockSurface(page);

	Bitu breakmod = dpi / 15;
	Bitu gapstart = (breakmod * 4) / 5;

	// Draw anti-aliased line
	for (Bitu x = fromx; x <= tox; x++)
	{
		// Skip parts if broken line or going over the border
		if ((!broken || (x % breakmod <= gapstart)) && (x < (Bitu)page->w))
		{
			if (y > 0 && (y - 1) < (Bitu)page->h)
				*((uint8_t*)page->pixels + x + (y - 1) * (Bitu)page->pitch) = 240;
			if (y < (Bitu)page->h)
				*((uint8_t*)page->pixels + x + y * (Bitu)page->pitch) = !broken ? 255 : 240;
			if (y + 1 < (Bitu)page->h)
				*((uint8_t*)page->pixels + x + (y + 1) * (Bitu)page->pitch) = 240;
		}
	}
	SDL_UnlockSurface(page);
}

// Page logical record: RGB palette and row-major indexed pixels. Pitch, padding,
// SDL allocation and lock state are destination resources, never saved identity.
// Inflight bit-image column history. Head position/dpi/color and page belong to
// the composed engine, not this record; never replay setupBitImage on import.
// Effective raster head, not command-derived defaults. Keep IEEE bit patterns:
// inch positions are accumulated by native arithmetic and rounded at pixel use.
// Effective page layout and tab history. Vertical count 255 is the reset
// sentinel (VT acts as LF), distinct from zero (VT acts as CR).
// Effective Unicode mapping can diverge from the selected codepage after ESC R.
// Restore values, not selectCodepage replay which would erase those overrides.
// Logical typography only. Rebinding a staged FT_Face is the composed owner's
// responsibility; updateFont here would mutate effective actcpi and replay work.
// Self-contained native font resource. No source pathname, native pointer or
// updateFont replay. FreeType owns face/size/charmap; retained backing owns bytes.
bool CPrinter::checkpointLogical(std::string &bytes) const {
    std::string output("PCore01",7);
    using Capture=bool(CPrinter::*)(std::string&)const;
    const Capture captures[]={&CPrinter::checkpointHandshake,&CPrinter::checkpointParser,
        &CPrinter::checkpointBitmap,&CPrinter::checkpointHead,&CPrinter::checkpointLayout,
        &CPrinter::checkpointMapping,&CPrinter::checkpointTypography};
    for(auto capture:captures){
        std::string child;
        if(!(this->*capture)(child) || child.size()>UINT32_MAX)return false;
        const uint32_t size=uint32_t(child.size());
        for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(size>>shift));
        output+=child;
    }
    bytes.swap(output);return true;
}

bool CPrinter::restoreLogical(const std::string &bytes,bool apply) {
    if(bytes.size()<7 || bytes.compare(0,7,"PCore01"))return false;
    using Install=bool(CPrinter::*)(const std::string&,bool);
    const Install installs[]={&CPrinter::restoreHandshake,&CPrinter::restoreParser,
        &CPrinter::restoreBitmap,&CPrinter::restoreHead,&CPrinter::restoreLayout,
        &CPrinter::restoreMapping,&CPrinter::restoreTypography};
    std::string children[7];size_t at=7;
    for(unsigned i=0;i<7;++i){
        if(bytes.size()-at<4)return false;
        uint32_t size=0;
        for(unsigned shift=0;shift<32;shift+=8)size|=uint32_t(uint8_t(bytes[at++]))<<shift;
        if(size>bytes.size()-at)return false;
        children[i]=bytes.substr(at,size);at+=size;
        const Install install=installs[i];
        if(!(this->*install)(children[i],false))return false;
    }
    if(at!=bytes.size())return false;
    // All allocations and child checks precede mutation. These logical codecs
    // assign fixed native storage only; resources are deliberately not included.
    if(apply)for(unsigned i=0;i<7;++i){
        const Install install=installs[i];
        if(!(this->*install)(children[i],true))
            E_Exit("Printer logical-core admission lost after mutation");
    }
    return true;
}

bool CPrinter::checkpointFont(std::string &bytes) const {
    if(!curFont){bytes="PF02";return true;}
    if(!curFont->stream || !curFont->size || !curFont->charmap)return false;
    FT_Stream stream=curFont->stream;
    if(!stream->size || stream->size>size_t(std::numeric_limits<FT_Long>::max()) ||
       stream->size>std::numeric_limits<size_t>::max()-100)return false;
    std::string output("PF02",4);
    const auto put=[&](int64_t value){
        for(unsigned shift=0;shift<64;shift+=8)output.push_back(char(uint64_t(value)>>shift));
    };
    FT_Matrix matrix;FT_Vector delta;FT_Get_Transform(curFont,&matrix,&delta);
    put(curFont->face_index);put(FT_Get_Charmap_Index(curFont->charmap));
    // Scalable faces consume effective scales; fixed strikes consume ppem.
    put(FT_IS_SCALABLE(curFont)?curFont->size->metrics.x_scale:curFont->size->metrics.x_ppem);
    put(FT_IS_SCALABLE(curFont)?curFont->size->metrics.y_scale:curFont->size->metrics.y_ppem);
    put(matrix.xx);put(matrix.xy);put(matrix.yx);put(matrix.yy);put(delta.x);put(delta.y);
    put(stream->size);output.resize(92+stream->size);
    if(stream->read){
        if(stream->read(stream,0,reinterpret_cast<unsigned char*>(&output[92]),stream->size)!=stream->size)return false;
    }else{
        if(!stream->base)return false;
        memcpy(&output[92],stream->base,stream->size);
    }
    bytes.swap(output);return true;
}

// Backing is declared first so the native face is destroyed before its bytes.
struct PrinterFontStage {
    std::shared_ptr<std::vector<unsigned char>> backing;
    std::unique_ptr<std::remove_pointer<FT_Face>::type,decltype(&FT_Done_Face)> face{nullptr,FT_Done_Face};
};
static bool StagePrinterFont(const std::string &bytes,FT_Library library,PrinterFontStage &result) {
    if(bytes.size()<4 || bytes.compare(0,4,"PF02"))return false;
    if(bytes.size()==4){
        return true;
    }
    if(bytes.size()<92)return false;
    int64_t values[11]={};
    for(unsigned i=0;i<11;++i){
        uint64_t bits=0;
        for(unsigned shift=0;shift<64;shift+=8)bits|=uint64_t(uint8_t(bytes[4+8*i+shift/8]))<<shift;
        memcpy(&values[i],&bits,8);
        if(values[i]<std::numeric_limits<FT_Long>::min() || values[i]>std::numeric_limits<FT_Long>::max())return false;
    }
    if(values[0]<0 || values[1]<0 || values[2]<=0 || values[3]<=0 ||
       values[10]<=0 || uint64_t(values[10])!=bytes.size()-92)return false;
    auto backing=std::make_shared<std::vector<unsigned char>>(bytes.begin()+92,bytes.end());
    FT_Face staged=nullptr;
    if(FT_New_Memory_Face(library,backing->data(),FT_Long(backing->size()),FT_Long(values[0]),&staged))return false;
    std::unique_ptr<std::remove_pointer<FT_Face>::type,decltype(&FT_Done_Face)> guard(staged,FT_Done_Face);
    if(values[1]>=staged->num_charmaps || FT_Set_Charmap(staged,staged->charmaps[values[1]]))return false;
    FT_Size_RequestRec request={FT_SIZE_REQUEST_TYPE_SCALES,FT_Long(values[2]),FT_Long(values[3]),0,0};
    if(FT_IS_SCALABLE(staged)) {
        if(FT_Request_Size(staged,&request))return false;
    } else {
        // Bitmap faces reject SCALES requests. Select the destination strike
        // whose effective logical ppem match; never substitute a nearby size.
        bool matched=false;
        for(int i=0;i<staged->num_fixed_sizes;++i){
            if(!FT_Select_Size(staged,i) && staged->size->metrics.x_ppem==values[2] &&
               staged->size->metrics.y_ppem==values[3]){matched=true;break;}
        }
        if(!matched)return false;
    }
    // Reject a backend that cannot realize the saved effective scales exactly.
    if(FT_IS_SCALABLE(staged) &&
       (staged->size->metrics.x_scale!=values[2] || staged->size->metrics.y_scale!=values[3]))return false;
    FT_Matrix matrix={FT_Fixed(values[4]),FT_Fixed(values[5]),FT_Fixed(values[6]),FT_Fixed(values[7])};
    FT_Vector delta={FT_Pos(values[8]),FT_Pos(values[9])};FT_Set_Transform(staged,&matrix,&delta);
    result.backing=std::move(backing);result.face.reset(guard.release());
    return true;
}

bool CPrinter::restoreFont(const std::string &bytes,bool apply) {
    PrinterFontStage staged;
    if(!StagePrinterFont(bytes,FTlib,staged))return false;
    if(apply){
        if(curFont)FT_Done_Face(curFont);
        curFont=staged.face.release();checkpointFontBytes.swap(staged.backing);
    }
    return true;
}

bool CPrinter::checkpointTypography(std::string &bytes) const {
    std::string output("PT01",4);
    output.push_back(char(style));output.push_back(char(style>>8));
    output.push_back(char(score));output.push_back(char(printQuality));
    output.push_back(char(LQtypeFace));output.push_back(char(multipoint));
    for(double value:{cpi,actcpi,extraIntraSpace,multiPointSize,multicpi,hmi}){
        uint64_t bits=0;memcpy(&bits,&value,8);
        for(unsigned shift=0;shift<64;shift+=8)output.push_back(char(bits>>shift));
    }
    if(!const_cast<CPrinter*>(this)->restoreTypography(output,false))return false;
    bytes.swap(output);return true;
}

bool CPrinter::restoreTypography(const std::string &bytes,bool apply) {
    if(bytes.size()!=58 || bytes.compare(0,4,"PT01") || uint8_t(bytes[9])>1)return false;
    const unsigned face=uint8_t(bytes[8]);
    if(face>11 && face!=30 && face!=31)return false;
    double values[6]={};
    for(unsigned i=0;i<6;++i){
        uint64_t bits=0;
        for(unsigned shift=0;shift<64;shift+=8)bits|=uint64_t(uint8_t(bytes[10+8*i+shift/8]))<<shift;
        memcpy(&values[i],&bits,8);
        if(!std::isfinite(values[i]))return false;
    }
    if(apply){
        style=uint16_t(uint8_t(bytes[4])|(unsigned(uint8_t(bytes[5]))<<8));
        score=uint8_t(bytes[6]);printQuality=uint8_t(bytes[7]);
        LQtypeFace=static_cast<Typeface>(face);multipoint=bytes[9]!=0;
        cpi=values[0];actcpi=values[1];extraIntraSpace=values[2];
        multiPointSize=values[3];multicpi=values[4];hmi=values[5];
    }
    return true;
}

bool CPrinter::checkpointMapping(std::string &bytes) const {
    if(curCharTable>3 || (msb!=0 && msb!=1 && msb!=255))return false;
    std::string output("PM01",4);
    output.push_back(char(curCharTable));output.push_back(char(msb));
    output.push_back(char(printUpperContr));
    const auto put=[&](uint16_t value){output.push_back(char(value));output.push_back(char(value>>8));};
    put(numPrintAsChar);
    for(uint16_t value:charTables)put(value);
    for(uint16_t value:curMap)put(value);
    bytes.swap(output);return true;
}

bool CPrinter::restoreMapping(const std::string &bytes,bool apply) {
    if(bytes.size()!=529 || bytes.compare(0,4,"PM01") || uint8_t(bytes[4])>3 ||
       (uint8_t(bytes[5])!=0 && uint8_t(bytes[5])!=1 && uint8_t(bytes[5])!=255) ||
       uint8_t(bytes[6])>1)return false;
    const auto word=[&](unsigned at){return uint16_t(uint8_t(bytes[at])|(unsigned(uint8_t(bytes[at+1]))<<8));};
    if(apply){
        curCharTable=uint8_t(bytes[4]);msb=uint8_t(bytes[5]);printUpperContr=bytes[6]!=0;
        numPrintAsChar=word(7);
        for(unsigned i=0;i<4;++i)charTables[i]=word(9+2*i);
        for(unsigned i=0;i<256;++i)curMap[i]=word(17+2*i);
    }
    return true;
}

bool CPrinter::checkpointLayout(std::string &bytes) const {
    std::string output("PL02",4);
    const auto put=[&](double value){
        uint64_t bits=0;memcpy(&bits,&value,8);
        for(unsigned shift=0;shift<64;shift+=8)output.push_back(char(bits>>shift));
    };
    for(double value:{topMargin,bottomMargin,rightMargin,leftMargin,pageWidth,
                     pageHeight,defaultPageWidth,defaultPageHeight,lineSpacing,definedUnit})put(value);
    output.push_back(char(numHorizTabs));output.push_back(char(numVertTabs));
    for(double value:horiztabs)put(value);
    for(double value:verttabs)put(value);
    if(!const_cast<CPrinter*>(this)->restoreLayout(output,false))return false;
    bytes.swap(output);return true;
}

bool CPrinter::restoreLayout(const std::string &bytes,bool apply) {
    if(bytes.size()!=470 || bytes.compare(0,4,"PL02"))return false;
    const unsigned horizontal=uint8_t(bytes[84]),vertical=uint8_t(bytes[85]);
    if(horizontal>32 || (vertical>16 && vertical!=255))return false;
    double values[58]={};
    for(unsigned i=0;i<58;++i){
        const unsigned at=i<10?4+8*i:86+8*(i-10);
        uint64_t bits=0;
        for(unsigned shift=0;shift<64;shift+=8)bits|=uint64_t(uint8_t(bytes[at+shift/8]))<<shift;
        memcpy(&values[i],&bits,8);
        if(!std::isfinite(values[i]))return false;
    }
    // Do not sort tabs or recompute geometry from defaults: consumers scan the
    // retained order and commands may have changed margins independently.
    if(apply){
        topMargin=values[0];bottomMargin=values[1];rightMargin=values[2];leftMargin=values[3];
        pageWidth=values[4];pageHeight=values[5];defaultPageWidth=values[6];
        defaultPageHeight=values[7];lineSpacing=values[8];definedUnit=values[9];
        numHorizTabs=uint8_t(horizontal);numVertTabs=uint8_t(vertical);
        for(unsigned i=0;i<32;++i)horiztabs[i]=values[10+i];
        for(unsigned i=0;i<16;++i)verttabs[i]=values[42+i];
    }
    return true;
}

bool CPrinter::checkpointHead(std::string &bytes) const {
    static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,
                  "printer head requires IEEE binary64");
    if(!std::isfinite(curX) || !std::isfinite(curY) || !dpi)return false;
    std::string output("PH01",4);
    for(double position:{curX,curY}){
        uint64_t bits=0;memcpy(&bits,&position,8);
        for(unsigned shift=0;shift<64;shift+=8)output.push_back(char(bits>>shift));
    }
    output.push_back(char(dpi));output.push_back(char(dpi>>8));
    output.push_back(char(color));bytes.swap(output);return true;
}

bool CPrinter::restoreHead(const std::string &bytes,bool apply) {
    if(bytes.size()!=23 || bytes.compare(0,4,"PH01"))return false;
    double positions[2]={};
    for(unsigned i=0;i<2;++i){
        uint64_t bits=0;
        for(unsigned shift=0;shift<64;shift+=8)
            bits|=uint64_t(uint8_t(bytes[4+8*i+shift/8]))<<shift;
        memcpy(&positions[i],&bits,8);
        if(!std::isfinite(positions[i]))return false;
    }
    const uint16_t resolution=uint16_t(uint8_t(bytes[20])|(unsigned(uint8_t(bytes[21]))<<8));
    if(!resolution)return false;
    if(apply){curX=positions[0];curY=positions[1];dpi=resolution;color=uint8_t(bytes[22]);}
    return true;
}

bool CPrinter::checkpointParser(std::string &bytes) const {
    std::string output("PC01",4);
    output.push_back(char(ESCCmd));output.push_back(char(ESCCmd>>8));
    output.push_back(char(ESCSeen));output.push_back(char(FSSeen));
    output.push_back(char(numParam));output.push_back(char(neededParam));
    output.append(reinterpret_cast<const char*>(params),20);
    output.push_back(char(densk));output.push_back(char(densl));
    output.push_back(char(densy));output.push_back(char(densz));
    // Counters bound the native params array; retain completed/stale params too:
    // later command dispatch reads fixed positions, not only the pending prefix.
    if(numParam>20 || neededParam>20)return false;
    bytes.swap(output);return true;
}

bool CPrinter::restoreParser(const std::string &bytes,bool apply) {
    if(bytes.size()!=34 || bytes.compare(0,4,"PC01") ||
       uint8_t(bytes[6])>1 || uint8_t(bytes[7])>1 ||
       uint8_t(bytes[8])>20 || uint8_t(bytes[9])>20)return false;
    if(apply){
        ESCCmd=uint16_t(uint8_t(bytes[4])|(unsigned(uint8_t(bytes[5]))<<8));
        ESCSeen=bytes[6]!=0;FSSeen=bytes[7]!=0;
        numParam=uint8_t(bytes[8]);neededParam=uint8_t(bytes[9]);
        memcpy(params,bytes.data()+10,20);
        densk=uint8_t(bytes[30]);densl=uint8_t(bytes[31]);
        densy=uint8_t(bytes[32]);densz=uint8_t(bytes[33]);
    }
    return true;
}

bool CPrinter::checkpointBitmap(std::string &bytes) const {
    std::string output("PB01",4);
    for(unsigned n:{unsigned(bitGraph.horizDens),unsigned(bitGraph.vertDens),unsigned(bitGraph.remBytes)}){
        output.push_back(char(n));output.push_back(char(n>>8));
    }
    output.push_back(char(bitGraph.adjacent));output.push_back(char(bitGraph.bytesColumn));
    output.push_back(char(bitGraph.readBytesColumn));
    output.append(reinterpret_cast<const char*>(bitGraph.column),6);
    if(!const_cast<CPrinter*>(this)->restoreBitmap(output,false))return false;
    bytes.swap(output);return true;
}

bool CPrinter::restoreBitmap(const std::string &bytes,bool apply) {
    if(bytes.size()!=19 || bytes.compare(0,4,"PB01") || uint8_t(bytes[10])>1)return false;
    auto staged=bitGraph;
    auto word=[&](unsigned at){return uint16_t(uint8_t(bytes[at])|(unsigned(uint8_t(bytes[at+1]))<<8));};
    staged.horizDens=word(4);staged.vertDens=word(6);staged.remBytes=word(8);
    staged.adjacent=bytes[10]!=0;staged.bytesColumn=uint8_t(bytes[11]);
    staged.readBytesColumn=uint8_t(bytes[12]);memcpy(staged.column,bytes.data()+13,6);
    if(staged.bytesColumn>6 || staged.readBytesColumn>6)return false;
    if(staged.remBytes && (!staged.horizDens || !staged.vertDens ||
       !staged.bytesColumn || staged.readBytesColumn>=staged.bytesColumn))return false;
    if(apply)bitGraph=staged;
    return true;
}

bool CPrinter::checkpointPage(std::string &bytes) const {
    if(!page || !page->format || page->format->BytesPerPixel!=1 ||
       !page->format->palette || page->format->palette->ncolors!=256 ||
       page->w<=0 || page->h<=0 || size_t(page->pitch)<size_t(page->w))return false;
    const size_t width=size_t(page->w),height=size_t(page->h);
    if(height>(std::numeric_limits<size_t>::max()-780)/width)return false;
    std::string output("PP01",4);
    for(unsigned value:{unsigned(page->w),unsigned(page->h)})
        for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(value>>shift));
    for(unsigned i=0;i<256;++i){const auto &color=page->format->palette->colors[i];
        output.push_back(char(color.r));output.push_back(char(color.g));output.push_back(char(color.b));}
    output.resize(780+width*height); // allocate before locking native storage
    if(SDL_LockSurface(page)!=0)return false;
    for(size_t y=0;y<height;++y)
        memcpy(&output[780+y*width],static_cast<const uint8_t*>(page->pixels)+y*page->pitch,width);
    SDL_UnlockSurface(page);bytes.swap(output);return true;
}

static bool StagePrinterPage(const std::string &bytes,bool construct,
        std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> &result) {
    if(bytes.size()<780 || bytes.compare(0,4,"PP01"))return false;
    unsigned dimensions[2]={};
    for(unsigned i=0;i<2;++i)for(unsigned shift=0;shift<32;shift+=8)
        dimensions[i]|=unsigned(uint8_t(bytes[4+4*i+shift/8]))<<shift;
    const size_t width=dimensions[0],height=dimensions[1];
    if(!width || !height || width>unsigned(std::numeric_limits<int>::max()) ||
       height>unsigned(std::numeric_limits<int>::max()) ||
       height>(std::numeric_limits<size_t>::max()-780)/width ||
       bytes.size()!=780+width*height)return false;
    if(!construct)return true;
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> staged(
        SDL_CreateRGBSurface(SDL_SWSURFACE,int(width),int(height),8,0,0,0,0),SDL_FreeSurface);
    if(!staged || !staged->format || !staged->format->palette ||
       staged->format->palette->ncolors!=256 || size_t(staged->pitch)<width)return false;
    for(unsigned i=0;i<256;++i){auto &color=staged->format->palette->colors[i];
        color.r=uint8_t(bytes[12+3*i]);color.g=uint8_t(bytes[13+3*i]);color.b=uint8_t(bytes[14+3*i]);}
    if(SDL_LockSurface(staged.get())!=0)return false;
    for(size_t y=0;y<height;++y)
        memcpy(static_cast<uint8_t*>(staged->pixels)+y*staged->pitch,bytes.data()+780+y*width,width);
    SDL_UnlockSurface(staged.get());
    result.reset(staged.release());
    return true;
}

bool CPrinter::restorePage(const std::string &bytes,bool apply) {
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> staged(nullptr,SDL_FreeSurface);
    if(!StagePrinterPage(bytes,apply,staged))return false;
    if(apply){SDL_Surface *old=page;page=staged.release();if(old)SDL_FreeSurface(old);}
    return true;
}

bool CPrinter::checkpointResources(std::string &bytes) const {
    std::string pixels,font;
    if(!checkpointPage(pixels) || !checkpointFont(font) || pixels.size()>UINT32_MAX)return false;
    std::string output("PRs01",5);
    for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(uint32_t(pixels.size())>>shift));
    output+=pixels;output+=font;bytes.swap(output);return true;
}

bool CPrinter::restoreResources(const std::string &bytes,bool apply) {
    if(bytes.size()<9 || bytes.compare(0,5,"PRs01"))return false;
    uint32_t size=0;
    for(unsigned shift=0;shift<32;shift+=8)size|=uint32_t(uint8_t(bytes[5+shift/8]))<<shift;
    if(size>bytes.size()-9)return false;
    // No live ownership changes until BOTH native resources are constructed.
    // Local declaration/destruction order keeps staged font backing alive.
    const auto pixels=bytes.substr(9,size),font=bytes.substr(9+size);
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> stagedPage(nullptr,SDL_FreeSurface);
    PrinterFontStage stagedFont;
    if(!StagePrinterPage(pixels,true,stagedPage) || !StagePrinterFont(font,FTlib,stagedFont))return false;
    if(apply){
        SDL_Surface *old=page;page=stagedPage.release();
        if(curFont)FT_Done_Face(curFont);
        curFont=stagedFont.face.release();checkpointFontBytes.swap(stagedFont.backing);
        if(old)SDL_FreeSurface(old);
    }
    return true;
}

// Effective method/multipage settings only. Live output resources are not
// represented here and must be staged by the complete output owner separately.
// Retain only successfully emitted PostScript bytes, not FILE internals. Native
// write failures invalidate the record; capture must not claim an exact prefix.
int CPrinter::writePostScript(FILE *file,const char *format,...) {
    // Most ASCII85 calls emit one character. Keep that hot path allocation-free,
    // and finish each va_list before any potentially throwing allocation.
    char local[256];
    va_list args;va_start(args,format);
    const int size=vsnprintf(local,sizeof(local),format,args);va_end(args);
    if(size<0){postScriptJobTracked=false;return -1;}
    std::vector<char> expanded;
    const char *text=local;
    if(size_t(size)>=sizeof(local)){
        expanded.resize(size_t(size)+1);
        va_start(args,format);
        const int repeated=vsnprintf(expanded.data(),expanded.size(),format,args);
        va_end(args);
        if(repeated!=size){postScriptJobTracked=false;return -1;}
        text=expanded.data();
    }
    // Reserve history before output effects. No allocation after successful write.
    if(postScriptJobTracked){
        if(size_t(size)>postScriptJobBytes.max_size()-postScriptJobBytes.size()){
            postScriptJobTracked=false;return -1;
        }
        const auto needed=postScriptJobBytes.size()+size_t(size);
        if(needed>postScriptJobBytes.capacity()){
            auto grown=postScriptJobBytes.capacity();
            if(grown<=postScriptJobBytes.max_size()/2)grown*=2;
            postScriptJobBytes.reserve(std::max(needed,grown));
        }
    }
    const size_t written=fwrite(text,1,size_t(size),file);
    if(written!=size_t(size) || ferror(file))postScriptJobTracked=false;
    else if(postScriptJobTracked)postScriptJobBytes.append(text,size_t(size));
    return written==size_t(size)?size:-1;
}

bool CPrinter::checkpointOutputJob(std::string &bytes) const {
    if(!postScriptCleanupPath.empty())return false;
    std::string out("PJo01",5);
    out.push_back(char(outputHandle!=nullptr));
    if(outputHandle){
        if(!output || strcasecmp(output,"ps") || !multipageOutput ||
           !postScriptJobTracked || ferror(static_cast<FILE*>(outputHandle)))return false;
        out.push_back(char(multiPageCounter));out.push_back(char(multiPageCounter>>8));
        out+=postScriptJobBytes;
    }
    bytes.swap(out);return true;
}

// Destination-private spool: preparation never opens/truncates the source job
// or publishes a host output. The caller transfers ownership only at install.
static bool StagePrinterOutputJob(const std::string &bytes,
                                 std::unique_ptr<FILE,decltype(&fclose)> &file,
                                 std::string &prefix,uint16_t &counter) {
    if(bytes.size()<6 || bytes.compare(0,5,"PJo01") || uint8_t(bytes[5])>1)return false;
    if(!bytes[5]){
        if(bytes.size()!=6)return false;
        // Successful absent-state preparation replaces an earlier staged job,
        // just as live preparation does; malformed input never touches it.
        file.reset();prefix.clear();counter=0;return true;
    }
    if(bytes.size()<8)return false;
    std::string stagedPrefix=bytes.substr(8);
    const uint16_t stagedCounter=uint16_t(uint8_t(bytes[6])) | uint16_t(uint8_t(bytes[7]))<<8;
    std::unique_ptr<FILE,decltype(&fclose)> staged(tmpfile(),fclose);
    if(!staged)return false;
    if(fwrite(stagedPrefix.data(),1,stagedPrefix.size(),staged.get())!=stagedPrefix.size() ||
       fflush(staged.get()) || ferror(staged.get()))return false;
    prefix.swap(stagedPrefix);counter=stagedCounter;file.swap(staged);
    return true;
}

bool CPrinter::checkpointOutputConfig(std::string &bytes) const {
    if(outputHandle && (!postScriptJobTracked || !output || strcasecmp(output,"ps") || !multipageOutput))return false;
    std::string captured("POc01",5);
    captured.push_back(char(output!=nullptr));captured.push_back(char(multipageOutput));
    if(output)captured+=output;
    bytes.swap(captured);return true;
}

bool CPrinter::restoreOutputConfig(const std::string &bytes,bool apply) {
    if(outputHandle || bytes.size()<7 || bytes.compare(0,5,"POc01") ||
       uint8_t(bytes[5])>1 || uint8_t(bytes[6])>1 ||
       (!bytes[5] && bytes.size()!=7) || bytes.find('\0',7)!=std::string::npos)return false;
    std::shared_ptr<std::string> method;
    if(bytes[5])method=std::make_shared<std::string>(bytes.substr(7));
    if(apply){
        checkpointOutputMethod.swap(method);
        output=checkpointOutputMethod?&(*checkpointOutputMethod)[0]:nullptr;
        multipageOutput=bytes[6]!=0;
    }
    return true;
}

bool CPrinter::checkpointStateCore(std::string &bytes) const {
    std::string logical,resources,config,future,job;
    if(!checkpointLogical(logical) || !checkpointOutputConfig(config) ||
       !checkpointResources(resources) || !checkpointFutureFonts(future) || !checkpointOutputJob(job) ||
       logical.size()>UINT32_MAX || config.size()>UINT32_MAX || future.size()>UINT32_MAX || job.size()>UINT32_MAX)return false;
    std::string output("PSc04",5);
    for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(uint32_t(logical.size())>>shift));
    output+=logical;
    for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(uint32_t(config.size())>>shift));
    output+=config;
    for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(uint32_t(future.size())>>shift));
    output+=future;
    for(unsigned shift=0;shift<32;shift+=8)output.push_back(char(uint32_t(job.size())>>shift));
    output+=job;output+=resources;bytes.swap(output);return true;
}

bool CPrinter::restoreStateCore(const std::string &bytes,bool apply) {
    // In-place adapter cannot overwrite a live FILE or its pending cleanup
    // locator. The service uses a detached engine and owns safe replacement;
    // accepting here would leak/discard the current resource before settlement.
    if(outputHandle || !postScriptCleanupPath.empty())return false;
    if(bytes.size()<9 || bytes.compare(0,5,"PSc04"))return false;
    uint32_t length=0;
    for(unsigned shift=0;shift<32;shift+=8)length|=uint32_t(uint8_t(bytes[5+shift/8]))<<shift;
    if(length>bytes.size()-9)return false;
    const auto logical=bytes.substr(9,length);
    size_t at=9+size_t(length);
    if(bytes.size()-at<4)return false;
    uint32_t configSize=0;
    for(unsigned shift=0;shift<32;shift+=8)configSize|=uint32_t(uint8_t(bytes[at++]))<<shift;
    if(configSize>bytes.size()-at)return false;
    const auto config=bytes.substr(at,configSize);at+=configSize;
    if(bytes.size()-at<4)return false;
    uint32_t futureSize=0;
    for(unsigned shift=0;shift<32;shift+=8)futureSize|=uint32_t(uint8_t(bytes[at++]))<<shift;
    if(futureSize>bytes.size()-at)return false;
    const auto future=bytes.substr(at,futureSize);at+=futureSize;
    if(bytes.size()-at<4)return false;
    uint32_t jobSize=0;
    for(unsigned shift=0;shift<32;shift+=8)jobSize|=uint32_t(uint8_t(bytes[at++]))<<shift;
    if(jobSize>bytes.size()-at)return false;
    const auto job=bytes.substr(at,jobSize),resources=bytes.substr(at+jobSize);
    // Detached bank staging must not replace the live bank during preflight.
    std::shared_ptr<std::vector<std::string>> stagedBank;

    if(!restoreOutputConfig(config,false))return false;
    // Retain the staged method allocation until the no-fail ownership transfer;
    // do not call the allocating public adapter after logical mutation.
    std::shared_ptr<std::string> method;
    if(config[5])method=std::make_shared<std::string>(config.substr(7));
    if(!restoreLogical(logical,false) || resources.size()<9 || resources.compare(0,5,"PRs01"))return false;
    uint32_t size=0;
    for(unsigned shift=0;shift<32;shift+=8)size|=uint32_t(uint8_t(resources[5+shift/8]))<<shift;
    if(size>resources.size()-9)return false;
    const auto pixels=resources.substr(9,size),font=resources.substr(9+size);
    std::unique_ptr<SDL_Surface,decltype(&SDL_FreeSurface)> stagedPage(nullptr,SDL_FreeSurface);
    PrinterFontStage stagedFont;
    if(!StagePrinterPage(pixels,true,stagedPage) || !StagePrinterFont(font,FTlib,stagedFont))return false;
    if(!StagePrinterFutureFonts(future,FTlib,stagedBank))return false;
    std::unique_ptr<FILE,decltype(&fclose)> stagedJob(nullptr,fclose);
    std::string stagedPrefix;uint16_t stagedCounter=0;
    if(!StagePrinterOutputJob(job,stagedJob,stagedPrefix,stagedCounter))return false;
    if(stagedJob && (!config[6] || !method || strcasecmp(method->c_str(),"ps")))return false;
    if(!apply)return true;
    // restoreLogical completes allocations/preflight before its first assignment.
    // Native resources are already staged: after logical mutation only no-fail
    // ownership transfers/destruction remain. No second native construction.
    if(!restoreLogical(logical,true))return false;
    postScriptJobBytes.swap(stagedPrefix);multiPageCounter=stagedCounter;
    postScriptJobPrivate=bool(stagedJob);postScriptJobTracked=bool(stagedJob);
    outputHandle=stagedJob.release();
    checkpointFutureFontBank.swap(stagedBank);
    checkpointOutputMethod.swap(method);
    output=checkpointOutputMethod?&(*checkpointOutputMethod)[0]:nullptr;
    multipageOutput=config[6]!=0;
    SDL_Surface *old=page;page=stagedPage.release();
    if(curFont)FT_Done_Face(curFont);
    curFont=stagedFont.face.release();checkpointFontBytes.swap(stagedFont.backing);
    if(old)SDL_FreeSurface(old);
    return true;
}

bool CPrinter::checkpointHandshake(std::string &bytes) const {
    std::string output("PA01",4);
    output.push_back(char(charRead));output.push_back(char(autoFeed));
    bytes.swap(output);return true;
}

bool CPrinter::restoreHandshake(const std::string &bytes,bool apply) {
    if(bytes.size()!=6 || bytes.compare(0,4,"PA01") ||
       uint8_t(bytes[4])>1 || uint8_t(bytes[5])>1)return false;
    if(apply){charRead=bytes[4]!=0;autoFeed=bytes[5]!=0;}
    return true;
}

void CPrinter::setAutofeed(bool feed)
{
	autoFeed = feed;
}

bool CPrinter::getAutofeed()
{
	return autoFeed;
}

bool CPrinter::isBusy()
{
	// We're never busy
	return false;
}

bool CPrinter::ack()
{
	// Acknowledge last char read
	if(charRead)
    {
		charRead=false;
		return true;
	}
	return false;
}

void CPrinter::setupBitImage(uint8_t dens, uint16_t numCols)
{
	switch (dens)
	{
	    case 0:
		    bitGraph.horizDens = 60;
		    bitGraph.vertDens = 60;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 1;
		    break;
	    case 1:
		    bitGraph.horizDens = 120;
		    bitGraph.vertDens = 60;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 1;
		    break;
	    case 2:
		    bitGraph.horizDens = 120;
		    bitGraph.vertDens = 60;
		    bitGraph.adjacent = false;
		    bitGraph.bytesColumn = 1;
		    break;
	    case 3:
		    bitGraph.horizDens = 60;
		    bitGraph.vertDens = 240;
		    bitGraph.adjacent = false;
		    bitGraph.bytesColumn = 1;
		    break;
	    case 4:
		    bitGraph.horizDens = 80;
		    bitGraph.vertDens = 60;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 1;
		    break;
	    case 6:
		    bitGraph.horizDens = 90;
		    bitGraph.vertDens = 60;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 1;
		    break;
	    case 32:
		    bitGraph.horizDens = 60;
		    bitGraph.vertDens = 180;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 3;
		    break;
	    case 33:
		    bitGraph.horizDens = 120;
		    bitGraph.vertDens = 180;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 3;
		    break;
	    case 38:
		    bitGraph.horizDens = 90;
		    bitGraph.vertDens = 180;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 3;
		    break;
	    case 39:
		    bitGraph.horizDens = 180;
		    bitGraph.vertDens = 180;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 3;
		    break;
	    case 40:
		    bitGraph.horizDens = 360;
		    bitGraph.vertDens = 180;
		    bitGraph.adjacent = false;
		    bitGraph.bytesColumn = 3;
		    break;
	    case 71:
		    bitGraph.horizDens = 180;
		    bitGraph.vertDens = 360;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 6;
		    break;
	    case 72:
		    bitGraph.horizDens = 360;
		    bitGraph.vertDens = 360;
		    bitGraph.adjacent = false;
		    bitGraph.bytesColumn = 6;
		    break;
	    case 73:
		    bitGraph.horizDens = 360;
		    bitGraph.vertDens = 360;
		    bitGraph.adjacent = true;
		    bitGraph.bytesColumn = 6;
		    break;
	    default:
		    LOG(LOG_MISC,LOG_ERROR)("PRINTER: Unsupported bit image density %i", dens);
	}

	bitGraph.remBytes = numCols * bitGraph.bytesColumn;
	bitGraph.readBytesColumn = 0;
}

void CPrinter::printBitGraph(uint8_t ch)
{
	bitGraph.column[bitGraph.readBytesColumn++] = ch;
	bitGraph.remBytes--;

	// Only print after reading a full column
	if (bitGraph.readBytesColumn < bitGraph.bytesColumn)
		return;

	double oldY = curY;

	SDL_LockSurface(page);

	// When page dpi is greater than graphics dpi, the drawn pixels get "bigger"
	Bitu pixsizeX = 1; 
	Bitu pixsizeY = 1;
	if(bitGraph.adjacent)
    {
		pixsizeX = dpi / bitGraph.horizDens > 0 ? dpi / bitGraph.horizDens : 1;
		pixsizeY = dpi / bitGraph.vertDens > 0 ? dpi / bitGraph.vertDens : 1;
	}
	// TODO figure this out for 360dpi mode in windows

//	Bitu pixsizeX = dpi/bitGraph.horizDens > 0? dpi/bitGraph.horizDens : 1;
//	Bitu pixsizeY = dpi/bitGraph.vertDens > 0? dpi/bitGraph.vertDens : 1;

	for (Bitu i = 0; i < bitGraph.bytesColumn; i++)
	{
        // for each byte
		for (Bitu j = 128; j != 0; j >>= 1)
        {
            // for each bit
			if (bitGraph.column[i] & j)
            {
				for (Bitu xx=0; xx<pixsizeX; xx++)
					for (Bitu yy=0; yy<pixsizeY; yy++)
                    {
						if (((PIXX + xx) < (Bitu)page->w) && ((PIXY + yy) < (Bitu)page->h))
							*((uint8_t*)page->pixels + (PIXX + xx) + (PIXY + yy)*page->pitch) |= (color | 0x1F);
					}
			} // else white pixel
			curY += (double)1 / (double)bitGraph.vertDens; // TODO line wrap?
		}
	}

	SDL_UnlockSurface(page);

	curY = oldY;

	bitGraph.readBytesColumn = 0;

	// Advance to the left
	curX += (double)1 / (double)bitGraph.horizDens;
}

void CPrinter::formFeed()
{
    if ((printdbcs==1 || (printdbcs==-1 && (TTF_using() || showdbcs)
#if defined(USE_TTF)
    && dbcs_sbcs
#endif
    )) && (IS_PC98_ARCH || isDBCSCP()) && lastchar>=0x80) {
        uint8_t ll=lastchar;
        lastchar=0;
        if (last3 && last2) {
            printChar(last3, last3>=176&&last3<=223&&last2>=176&&last2<=223?1:0);
            lastchar=last3;
            printChar(last2, last3>=176&&last3<=223&&last2>=176&&last2<=223?1:0);
            lastchar=last2;
            printChar(ll, 1);
        } else if (last2) {
            printChar(last2, 0);
            lastchar=last2;
            printChar(ll, 0);
        } else
            printChar(lastchar, 1);
    }
    lastchar=lasttick=0;
    last2=last3=0;
    box2=box3=false;

	// Don't output blank pages
	newPage(!isBlank(), true);
	finishMultipage();
}

static void findNextName(const char* front, const char* ext, char* fname)
{
	int i = 1;
	Bitu slen = (Bitu)document_path.size();
	if(slen > (200 - 15))
    {
		fname[0] = 0;
		return;
	}

    FILE *test = NULL;
	do
	{
		strcpy(fname, document_path.c_str());
#ifdef WIN32
		const char* const pathstring = "\\%s%d%s";
#else 
		const char* const pathstring = "/%s%d%s";
#endif
		sprintf(fname + strlen(fname), pathstring, front, i++, ext);
		test = fopen(fname, "rb");
		if (test != NULL) fclose(test);
	}
	while (test != NULL);
}

void CPrinter::doAction(const char *fname) {
    std::string action;
    if (actstd.size()) {
        action=actstd;
        bool fail=false;
#if defined(WIN32)
        bool q=false;
        int pos=-1;
        std::string para=fname;
        for (int i=0; i<action.size(); i++) {
            if (action[i]=='"') q=!q;
            else if (action[i]==' ' && !q) {
                pos=i;
                break;
            }
        }
        if (pos>-1) {
            para=action.substr(pos+1)+" "+fname;
            action=action.substr(0, pos);
        }
        fail=(INT_PTR)ShellExecute(NULL, "open", action.c_str(), para.c_str(), NULL, shellhide?SW_HIDE:SW_NORMAL)<=32;
#else
        fail=system((action+" "+fname).c_str())!=0;
#endif
        if (acterr.size()&&fail) {
            action=acterr;
#if defined(WIN32)
            q=false;
            pos=-1;
            para=fname;
            for (int i=0; i<action.size(); i++) {
                if (action[i]=='"') q=!q;
                else if (action[i]==' ' && !q) {
                    pos=i;
                    break;
                }
            }
            if (pos>-1) {
                para=action.substr(pos+1)+" "+fname;
                action=action.substr(0, pos);
            }
            fail=(INT_PTR)ShellExecute(NULL, "open", action.c_str(), para.c_str(), NULL, shellhide?SW_HIDE:SW_NORMAL)<=32;
#else
            fail=system((action+" "+fname).c_str())!=0;
#endif
        }
        if (fail) systemmessagebox("Error", "The requested file handler failed to complete.", "ok","error", 1);
    }
}

bool CPrinter::outputPage()
{
	char fname[512];

	if (strcasecmp(output, "printer") == 0)
	{
#if defined (WIN32)
		// You'll need the mouse for the print dialog
		if (mouselocked)
			 GFX_CaptureMouse();
        if (!device.size() || printerDC==NULL) getPrinterContext();

		uint16_t physW = GetDeviceCaps(printerDC, PHYSICALWIDTH);
		uint16_t physH = GetDeviceCaps(printerDC, PHYSICALHEIGHT);

        int printW = GetDeviceCaps(printerDC, HORZRES);
        int printH = GetDeviceCaps(printerDC, VERTRES);

        int offsetX = GetDeviceCaps(printerDC, PHYSICALOFFSETX);
        int offsetY = GetDeviceCaps(printerDC, PHYSICALOFFSETY);

        int dpiX = GetDeviceCaps(printerDC, LOGPIXELSX);
        int dpiY = GetDeviceCaps(printerDC, LOGPIXELSY);

        int minMarginX = (int)(dpiX * 0.118);
        int minMarginY = (int)(dpiY * 0.118);

        if(offsetX == 0 && offsetY == 0) {
            int marginX = (offsetX > minMarginX) ? offsetX : minMarginX;
            int marginY = (offsetY > minMarginY) ? offsetY : minMarginY;
            offsetX += marginX;
            offsetY += marginY;
            printW -= marginX * 2;
            printH -= marginY * 2;
        }

		double scaleW, scaleH;
        scaleW = (double)printW / (double)page->w;
        scaleH = (double)printH / (double)page->h;

		// Start new printer job?
		if (outputHandle == NULL)
		{
			DOCINFO docinfo;
			memset(&docinfo, 0, sizeof(docinfo));
			docinfo.cbSize = sizeof(docinfo);
			docinfo.lpszDocName = "DOSBox-X Printer";
			docinfo.lpszOutput = NULL;
			docinfo.lpszDatatype = NULL;
			docinfo.fwType = 0;

			if (StartDoc(printerDC, &docinfo)<=0) {
                LOG_MSG("PRINTER: Cannot start print.");
                return false;
            }
			multiPageCounter = 1;
		}

		if (StartPage(printerDC) < 0)
        {
			LOG_MSG("PRINTER: Cannot start page.");
			return false;
		}

        // Create a memory DC for the printer bitmap
        HDC memHDC = CreateCompatibleDC(printerDC);

        // Set up a BITMAPINFO for an 8-bit DIBSection (top-down)
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = page->w;
        bmi.bmiHeader.biHeight = -((LONG)page->h);
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* pBits = nullptr;
        HBITMAP bitmap = CreateDIBSection(printerDC, &bmi, DIB_RGB_COLORS, &pBits, NULL, 0);
        HBITMAP oldBitmap = (HBITMAP)SelectObject(memHDC, bitmap);

        if(!bitmap || !pBits) {
            LOG_MSG("PRINTER: CreateDIBSection failed");
            DeleteDC(memHDC);
            EndPage(printerDC);
            return false;
        }

        if(!oldBitmap) {
            LOG_MSG("PRINTER: SelectObject failed");
            DeleteObject(bitmap);
            DeleteDC(memHDC);
            EndPage(printerDC);
            return false;
        }

        if(SDL_LockSurface(page) != 0) {
            LOG_MSG("PRINTER: SDL_LockSurface failed");
            SelectObject(memHDC, oldBitmap);
            DeleteObject(bitmap);
            DeleteDC(memHDC);
            EndPage(printerDC);
            return false;
        }

        for(int y = 0; y < page->h; y++) {
            uint8_t* src = (uint8_t*)page->pixels + y * page->pitch;
            uint32_t* dst = (uint32_t*)pBits + y * page->w;

            for(int x = 0; x < page->w; x++) {

                uint8_t r, g, b;

                if(page->format->BytesPerPixel == 1) {
                    uint8_t idx = src[x];

                    if(page->format->palette) {
                        SDL_Color c = page->format->palette->colors[idx];
                        r = c.r; g = c.g; b = c.b;
                    }
                    else {
                        r = g = b = idx;
                    }
                }
                else {
                    uint32_t pixel;
                    memcpy(&pixel, src + x * page->format->BytesPerPixel,
                        page->format->BytesPerPixel);
                    SDL_GetRGB(pixel, page->format, &r, &g, &b);
                }

                dst[x] = (b) | (g << 8) | (r << 16);
            }
        }

        SDL_UnlockSurface(page);

        double scale = (scaleW < scaleH) ? scaleW : scaleH;
        int drawW = (int)(page->w * scale);
        int drawH = (int)(page->h * scale);
        int drawX = offsetX + (printW - drawW) / 2;
        int drawY = offsetY + (printH - drawH) / 2;

        // Stretch and copy the bitmap from the memory DC to the printer DC, scaling it to the printer's physical dimensions
        StretchBlt(printerDC, drawX, drawY, drawW, drawH, memHDC, 0, 0, page->w, page->h, SRCCOPY);

		EndPage(printerDC);

		if (multipageOutput)
		{
			multiPageCounter++;
			outputHandle = printerDC;
		}
		else
		{
			EndDoc(printerDC);
			outputHandle = NULL;
		}
        SelectObject(memHDC, oldBitmap);
        DeleteObject(bitmap);
		DeleteDC(memHDC);
#else
		LOG_MSG("PRINTER: Direct printing not supported under this OS");
#endif
	}
#ifdef C_LIBPNG
	else if (strcasecmp(output, "png") == 0)
	{
		// Find a page that does not exists
		findNextName("page", ".png", &fname[0]);
	
		png_structp png_ptr;
		png_infop info_ptr;
		Bitu i;

		/* Open the actual file */
		FILE* fp = fopen(fname,"wb");
		if (!fp) 
		{
			LOG(LOG_MISC,LOG_ERROR)("PRINTER: Can't open file %s for printer output", fname);
			return false;
		}

		/* First try to allocate the png structures */
		png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
        if(!png_ptr) {
            fclose(fp);
            return false;
        }
		info_ptr = png_create_info_struct(png_ptr);
		if (!info_ptr)
        {
			png_destroy_write_struct(&png_ptr, (png_infopp)NULL);
            fclose(fp);
            return false;
		}

		/* Finalize the initing of png library */
		png_init_io(png_ptr, fp);
		png_set_compression_level(png_ptr, Z_BEST_COMPRESSION);
		
		/* set other zlib parameters */
		png_set_compression_mem_level(png_ptr, 8);
		png_set_compression_strategy(png_ptr, Z_DEFAULT_STRATEGY);
		png_set_compression_window_bits(png_ptr, 15);
		png_set_compression_method(png_ptr, 8);
		png_set_compression_buffer_size(png_ptr, 8192);
		
		png_set_IHDR(png_ptr, info_ptr, page->w, page->h,
			8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
			PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
		
        if(SDL_LockSurface(page) != 0) {
            LOG_MSG("PRINTER: SDL_LockSurface failed");
            png_destroy_write_struct(&png_ptr, &info_ptr);
            fclose(fp);
            return false;
        }

        const int width = page->w;
        const int height = page->h;

		// Allocate an array of scanline pointers
        std::vector<uint8_t> image(width* height * 3);
        std::vector<png_bytep> row_pointers(height);

		for (i = 0; i < height; i++) 
            row_pointers[i] = image.data() + i * width * 3;

        for(int y = 0; y < height; y++) {
            uint8_t* src = (uint8_t*)page->pixels + y * page->pitch;
            uint8_t* dst = image.data() + y * width * 3;

            for(int x = 0; x < width; x++) {

                uint8_t r = 0, g = 0, b = 0;

                switch(page->format->BytesPerPixel) {

                case 1: {
                    uint8_t idx = src[x];
                    if(page->format->palette) {
                        SDL_Color c = page->format->palette->colors[idx];
                        r = c.r; g = c.g; b = c.b;
                    }
                    else {
                        r = g = b = idx;
                    }
                    break;
                }

                case 2: {
                    uint16_t pixel = *(uint16_t*)(src + x * 2);
                    SDL_GetRGB(pixel, page->format, &r, &g, &b);
                    break;
                }

                case 3: {
                    uint8_t* p = src + x * 3;
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
                    uint32_t pixel = (p[0] << 16) | (p[1] << 8) | p[2];
#else
                    uint32_t pixel = p[0] | (p[1] << 8) | (p[2] << 16);
#endif
                    SDL_GetRGB(pixel, page->format, &r, &g, &b);
                    break;
                }

                case 4: {
                    uint32_t pixel = *(uint32_t*)(src + x * 4);
                    SDL_GetRGB(pixel, page->format, &r, &g, &b);
                    break;
                }
                }

                dst[x * 3 + 0] = r;
                dst[x * 3 + 1] = g;
                dst[x * 3 + 2] = b;
            }
        }


        SDL_UnlockSurface(page);

        // tell the png library what to encode.
        png_set_rows(png_ptr, info_ptr, row_pointers.data());
		
		// Write image to file
		png_write_png(png_ptr, info_ptr, 0, NULL);

		/*close file*/
		fclose(fp);
	
		/*Destroy PNG structs*/
		png_destroy_write_struct(&png_ptr, &info_ptr);
		
		doAction(fname);
	}
#endif
	else if (strcasecmp(output, "ps") == 0)
	{
        // Acquire pixels before creating/appending host output or advancing the
        // job counter. A failed native lock must not emit a partial page.
        if(SDL_LockSurface(page)!=0){LOG_MSG("PRINTER: SDL_LockSurface failed");return false;}
        if(!materializeOutputJob()){SDL_UnlockSurface(page);return false;}
		FILE* psfile = NULL;
		
		// Continue postscript file?
		if (outputHandle != NULL)
			psfile = (FILE*)outputHandle;

		// Create new file?
		if (psfile == NULL)
		{
			if (!multipageOutput)
				findNextName("page", ".ps", &fname[0]);
			else
				findNextName("doc", ".ps", &fname[0]);

			psfile = fopen(fname, "wb");
			if (!psfile) 
			{
				LOG(LOG_MISC,LOG_ERROR)("PRINTER: Can't open file %s for printer output", fname);
                SDL_UnlockSurface(page);
				return false;
			}

            // A new job starts at this owner boundary. Previously emitted jobs
            // are not replayed; capture only retains this in-flight byte prefix.
            postScriptJobBytes.clear();postScriptJobTracked=true;
			// Print header
			writePostScript(psfile, "%%!PS-Adobe-3.0\n");
			writePostScript(psfile, "%%%%Pages: (atend)\n");
			writePostScript(psfile, "%%%%BoundingBox: 0 0 %i %i\n", (uint16_t)(defaultPageWidth * 72), (uint16_t)(defaultPageHeight * 72));
			writePostScript(psfile, "%%%%Creator: DOSBox-X Virtual Printer\n");
			writePostScript(psfile, "%%%%DocumentData: Clean7Bit\n");
			writePostScript(psfile, "%%%%LanguageLevel: 2\n");
			writePostScript(psfile, "%%%%EndComments\n");
			multiPageCounter = 1;
		}

		writePostScript(psfile, "%%%%Page: %i %i\n", multiPageCounter, multiPageCounter);
		writePostScript(psfile, "%i %i scale\n", (uint16_t)(defaultPageWidth * 72), (uint16_t)(defaultPageHeight * 72));
		writePostScript(psfile, "%i %i 8 [%i 0 0 -%i 0 %i]\n", page->w, page->h, page->w, page->h, page->h);
		writePostScript(psfile, "currentfile\n");
		writePostScript(psfile, "/ASCII85Decode filter\n");
		writePostScript(psfile, "/RunLengthDecode filter\n");
		writePostScript(psfile, "image\n");



		uint32_t pix = 0;
		uint32_t numpix = page->h * page->w;
		ASCII85BufferPos = ASCII85CurCol = 0;

		while (pix < numpix)
		{
			// Compress data using RLE
			if ((pix < numpix - 2) && (getPixel(pix) == getPixel(pix + 1)) && (getPixel(pix) == getPixel(pix + 2)))
			{
				// Found three or more pixels with the same color
				uint8_t sameCount = 3;
				uint8_t col = getPixel(pix);
				while (sameCount < 128 && sameCount + pix < numpix && col == getPixel(pix + sameCount))
					sameCount++;

				fprintASCII85(psfile, 257 - sameCount);
				fprintASCII85(psfile, 255 - col);

				// Skip ahead
				pix += sameCount;
			}
			else
			{
				// Find end of heterogeneous area
				uint8_t diffCount = 1;
				while (
                    diffCount < 128 && diffCount + pix < numpix && 
					(
				        (diffCount + pix < numpix - 2) || (getPixel(pix + diffCount) != getPixel(pix + diffCount+1)) || (getPixel(pix + diffCount) != getPixel(pix + diffCount+2))
					)
                ) diffCount++;

				fprintASCII85(psfile, diffCount-1);
				for (uint8_t i = 0; i < diffCount; i++)
					fprintASCII85(psfile, 255 - getPixel(pix++));
			}
		}

		// Write EOD for RLE and ASCII85
		fprintASCII85(psfile, 128);
		fprintASCII85(psfile, 256);

		SDL_UnlockSurface(page);

		writePostScript(psfile, "showpage\n");
        if(ferror(psfile))postScriptJobTracked=false;

		if (multipageOutput)
		{
			multiPageCounter++;
			outputHandle = psfile;
		}
		else
		{
			writePostScript(psfile, "%%%%Pages: 1\n");
			writePostScript(psfile, "%%%%EOF\n");
			fclose(psfile);
			outputHandle = NULL;
			doAction(fname);
		}
	}
	else
	{	
		// Find a page that does not exists
		findNextName("page", ".bmp", &fname[0]);
		SDL_SaveBMP(page, fname);
		doAction(fname);
	}
    return true;
}

void CPrinter::fprintASCII85(FILE* f, uint16_t b)
{
	if (b != 256)
	{
		if (b < 256)
			ASCII85Buffer[ASCII85BufferPos++] = (uint8_t)b;

		if (ASCII85BufferPos == 4 || b == 257)
		{
			uint32_t num = (uint32_t)ASCII85Buffer[0] << 24 | (uint32_t)ASCII85Buffer[1] << 16 | (uint32_t)ASCII85Buffer[2] << 8 | (uint32_t)ASCII85Buffer[3];

			// Deal with special case
			if (num == 0 && b != 257)
			{
				writePostScript(f, "z");
				if (++ASCII85CurCol >= 79)
				{
					ASCII85CurCol = 0;
					writePostScript(f, "\n");
				}
			}
			else
			{
				char buffer[5];
				for (int8_t i = 4; i >= 0; i--)
				{
					buffer[i] = (uint8_t)((uint32_t)num % (uint32_t)85);
					buffer[i] += 33;
					num /= (uint32_t)85;
				}

				// Make sure a line never starts with a % (which may be mistaken as start of a comment)
				if (ASCII85CurCol == 0 && buffer[0] == '%')
					writePostScript(f, " ");
				
				for (int i = 0; i < ((b != 257) ? 5 : ASCII85BufferPos + 1); i++)
				{
					writePostScript(f, "%c", buffer[i]);
					if (++ASCII85CurCol >= 79)
					{
						ASCII85CurCol = 0;
						writePostScript(f, "\n");
					}
				}
			}

			ASCII85BufferPos = 0;
		}

	}
	else // Close string
	{
		// Partial tuple if there are still bytes in the buffer
		if (ASCII85BufferPos > 0)
		{
			for (uint8_t i = ASCII85BufferPos; i < 4; i++)
				ASCII85Buffer[i] = 0;

			fprintASCII85(f, 257);
		}

		writePostScript(f, "~");
		writePostScript(f, ">\n");
	}
}

// Publication is deferred to a normal output consumer, never archive install.
// Destination naming is resolved there; no source host filename/handle is reused.
bool CPrinter::materializeOutputJob() {
    if(!postScriptJobPrivate)return true;
    if(!outputHandle || !postScriptJobTracked)return false;
    // Failed cleanup is an outstanding owned effect, not permission to choose
    // another name and leak the partial output. Retry only its exact locator.
    if(!postScriptCleanupPath.empty()){
        if(remove(postScriptCleanupPath.c_str()))return false;
        postScriptCleanupPath.clear();
    }
    char name[CROSS_LEN];findNextName("doc",".ps",name);
    // Allocate the receipt before creating a file. No allocating bookkeeping
    // after a failed write/unlink can erase the path of that effect.
    std::string ownedPath(name);
    FILE *destination=fopen(name,"w+bx");
    if(!destination)return false;
    postScriptCleanupPath.swap(ownedPath);
    const bool ok=fwrite(postScriptJobBytes.data(),1,postScriptJobBytes.size(),destination)==postScriptJobBytes.size() &&
                  !fflush(destination) && !ferror(destination);
    if(!ok){
        fclose(destination);
        if(!remove(postScriptCleanupPath.c_str()))postScriptCleanupPath.clear();
        else LOG_MSG("PRINTER: pending output cleanup failed: %s",postScriptCleanupPath.c_str());
        return false;
    }
    postScriptCleanupPath.clear();
    fclose(static_cast<FILE*>(outputHandle));outputHandle=destination;
    postScriptJobPrivate=false;
    return true;
}

void CPrinter::finishMultipage()
{
    if(!materializeOutputJob())return;
	if (outputHandle != NULL)
	{
		if (strcasecmp(output, "ps") == 0)
		{
			FILE* psfile = (FILE*)outputHandle;
			writePostScript(psfile, "%%%%Pages: %i\n", multiPageCounter);
			writePostScript(psfile, "%%%%EOF\n");
			fclose(psfile);
		}
		else if (strcasecmp(output, "printer") == 0)
		{
#if defined (WIN32)
			if (printerDC) EndDoc(printerDC);
#endif
		}
		outputHandle = NULL;
	}
}

bool CPrinter::isBlank()
{
	bool blank = true;

	SDL_LockSurface(page);

	for (uint16_t y = 0; y < page->h; y++)
		for (uint16_t x = 0; x < page->w; x++)
			if (*((uint8_t*)page->pixels + x + (y * page->pitch)) != 0)
				blank = false;

	SDL_UnlockSurface(page);
	return blank;
}

uint8_t CPrinter::getPixel(uint32_t num)
{
	// Respect the pitch
	return *((uint8_t*)page->pixels + (num % page->w) + ((num / page->w) * page->pitch));
}

static uint8_t dataregister; // contents of the parallel port data register

Bitu PRINTER_readdata(Bitu port,Bitu iolen)
{
    (void)port;
    (void)iolen;
	return dataregister;
}

void PRINTER_writedata(Bitu port,Bitu val,Bitu iolen)
{
    (void)port;
    (void)iolen;
	dataregister = (uint8_t)val;
}
uint8_t controlreg = 0x04;

bool PRINTER_CheckpointState(std::string &bytes,bool capture,bool apply) {
    try {
    // Capture is read-only. A private imported spool has no external job to
    // finish, so replacement safely destroys it after all staging succeeds.
    // Materialized host jobs/pending cleanup effects still require settlement.
    if(!capture && defaultPrinter && !defaultPrinter->canReplaceOutput())return false;
    if(capture){
        std::string service,engine;
        if(!PRINTER_CheckpointService(service,true,false) || service.size()>UINT32_MAX ||
           (defaultPrinter && !defaultPrinter->checkpointStateCore(engine)))return false;
        std::string out("PSt01",5);
        for(unsigned shift=0;shift<32;shift+=8)out.push_back(char(uint32_t(service.size())>>shift));
        out+=service;out.push_back(char(defaultPrinter!=nullptr));out+=engine;
        bytes.swap(out);return true;
    }
    if(bytes.size()<10 || bytes.compare(0,5,"PSt01"))return false;
    uint32_t size=0;
    for(unsigned shift=0;shift<32;shift+=8)size|=uint32_t(uint8_t(bytes[5+shift/8]))<<shift;
    if(size>bytes.size()-10)return false;
    auto service=bytes.substr(9,size);
    const auto present=uint8_t(bytes[9+size]);
    if(present>1 || (!present && bytes.size()!=10+size_t(size)) ||
       !PRINTER_CheckpointService(service,false,false))return false;
    std::unique_ptr<CPrinter> staged;
    if(present){
        staged=CPrinter::StageStateCore(bytes.substr(10+size_t(size)));
        if(!staged)return false;
    }
    if(!apply)return true;
    // Service allocations/preflight finish before its first assignment; native
    // engine already constructed. Afterwards only pointer transfer/destruction.
    if(!PRINTER_CheckpointService(service,false,true))return false;
    CPrinter *old=defaultPrinter;defaultPrinter=staged.release();delete old;
    return true;
    } catch(const std::bad_alloc &) {
        // Capture swaps only completed bytes. Install allocates/stages everything
        // before service config's first assignment, followed by fixed stores and
        // native ownership transfer only. Allocation refusal is therefore pre-effect.
        return false;
    }
}

bool PRINTER_PrepareDormant(const std::string &bytes,std::function<bool()> &commit) {
    // No creation/destruction, font work or output effects at either phase.
    if(defaultPrinter || bytes.size()<10 || bytes.compare(0,5,"PSt01"))return false;
    const auto u32=[](const std::string &s,size_t at){
        uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(uint8_t(s[at+i]))<<(8*i);return v;
    };
    const auto n=u32(bytes,5);
    if(n!=bytes.size()-10 || bytes.back()!=0)return false;
    const auto service=bytes.substr(9,n);
    if(service.size()<5 || service.compare(0,5,"PSs01"))return false;
    std::string parts[3];size_t at=5;
    for(auto &part:parts){
        if(service.size()-at<4)return false;
        const auto length=u32(service,at);at+=4;
        if(length>service.size()-at)return false;
        part=service.substr(at,length);at+=length;
    }
    if(at!=service.size() || !PRINTER_CheckpointInput(parts[1],false,false) ||
       !PRINTER_CheckpointLatches(parts[2],false,false))return false;
    std::string config;
    if(!PRINTER_CheckpointConfig(config,true,false) || parts[0]!=config)return false;
    // Keep exact native configuration for allocation-free revalidation. Paths
    // are local resources, not rewritten by a load of dormant service history.
    const auto dpi=confdpi,width=confwidth,height=confheight;
    const auto timeout=printer_timout;
    const auto multipage=confmultipageOutput,hide=shellhide;
    const auto dbcs=printdbcs;
    const std::string method(confoutputDevice),doc=document_path,font=font_path,
                      dev=device,out=actstd,err=acterr;
    const auto tick=u32(parts[1],4);
    const auto input=parts[1],latches=parts[2];
    commit=[=]() mutable {
        if(defaultPrinter || confdpi!=dpi || confwidth!=width || confheight!=height ||
           printer_timout!=timeout || confmultipageOutput!=multipage || shellhide!=hide ||
           printdbcs!=dbcs || method!=confoutputDevice || doc!=document_path ||
           font!=font_path || dev!=device || out!=actstd || err!=acterr)return false;
        lasttick=tick;lastchar=uint8_t(input[8]);last2=uint8_t(input[9]);last3=uint8_t(input[10]);
        lastlead=input[11]!=0;lastbox=input[12]!=0;box2=input[13]!=0;box3=input[14]!=0;
        dataregister=uint8_t(latches[4]);controlreg=uint8_t(latches[5]);timeout_dirty=latches[6]!=0;
        return true;
    };
    return true;
}

bool PRINTER_CheckpointService(std::string &bytes,bool capture,bool apply) {
    using Adapter=bool(*)(std::string&,bool,bool);
    const Adapter adapters[]={PRINTER_CheckpointConfig,PRINTER_CheckpointInput,PRINTER_CheckpointLatches};
    std::string children[3];
    if(capture){
        std::string out("PSs01",5);
        for(unsigned i=0;i<3;++i){
            if(!adapters[i](children[i],true,false) || children[i].size()>UINT32_MAX)return false;
            for(unsigned shift=0;shift<32;shift+=8)out.push_back(char(uint32_t(children[i].size())>>shift));
            out+=children[i];
        }
        bytes.swap(out);return true;
    }
    if(bytes.size()<5 || bytes.compare(0,5,"PSs01"))return false;
    size_t at=5;
    for(unsigned i=0;i<3;++i){
        if(bytes.size()-at<4)return false;
        uint32_t size=0;
        for(unsigned shift=0;shift<32;shift+=8)size|=uint32_t(uint8_t(bytes[at++]))<<shift;
        if(size>bytes.size()-at)return false;
        children[i]=bytes.substr(at,size);at+=size;
        if(!adapters[i](children[i],false,false))return false;
    }
    if(at!=bytes.size())return false;
    // Config allocates before its own assignments; input/latches are fixed stores.
    // All child strings allocated above. No event or device-register replay.
    if(apply)for(unsigned i=0;i<3;++i)
        if(!adapters[i](children[i],false,true))E_Exit("Printer service admission lost after mutation");
    return true;
}

bool PRINTER_CheckpointLatches(std::string &bytes,bool capture,bool apply) {
    if(capture){
        std::string output("PR01",4);
        output.push_back(char(dataregister));output.push_back(char(controlreg));
        output.push_back(char(timeout_dirty));bytes.swap(output);return true;
    }
    if(bytes.size()!=7 || bytes.compare(0,4,"PR01") || uint8_t(bytes[6])>1)return false;
    if(apply){
        dataregister=uint8_t(bytes[4]);controlreg=uint8_t(bytes[5]);
        timeout_dirty=bytes[6]!=0;
    }
    return true;
}


Bitu PRINTER_readstatus(Bitu port,Bitu iolen)
{
    (void)port;
    (void)iolen;
	//LOG_MSG("PRINTER_readstatus CS:IP %8x:%8x",SegValue(cs),reg_eip);
	// Don't create a CPrinter unless the program really wants to print
	// Return standard: No error, printer online, no ack and not busy
	if (!defaultPrinter)
		return 0xdf;

	// Printer is always online and never reports an error
	uint8_t status = 0x1f;// 0x18;

//	if (controlreg&0x08==0)
//		status |= 0x10;

	if (!defaultPrinter->isBusy())
		status |= 0x80;

	if (!defaultPrinter->ack())
		status |= 0x40;

	return status;
}

void FormFeed(bool pressed)
{
	if (pressed)
		if (defaultPrinter)
        {
			PIC_RemoveEvents(PRINTER_EventHandler);
			if (printer_timout) timeout_dirty = false;
			
			defaultPrinter->formFeed();
		}
}

void PrintScreen(const char *text, uint16_t len)
{
    if (!defaultPrinter) defaultPrinter = new CPrinter(confdpi, confwidth, confheight, confoutputDevice, confmultipageOutput);
    for (int i=0; i<len; i++) defaultPrinter->printChar(text[i]);
    FormFeed(true);
}

void PrintText(bool pressed) {
    if (!pressed) return;
    if (!PRINTER_isInited()) {
        systemmessagebox("Error","Printer support is not enabled in the configuration.","ok", "error", 1);
        return;
    }
    if (!CurMode||CurMode->type!=M_TEXT) {
        systemmessagebox("Error","The current DOS screen is not in text mode.","ok", "error", 1);
        return;
    }
    uint16_t len=0;
    const char* text = Mouse_GetSelected(0,0,(int)(currentWindowWidth-1-sdl.clip.x),(int)(currentWindowHeight-1-sdl.clip.y),(int)(currentWindowWidth-sdl.clip.x),(int)(currentWindowHeight-sdl.clip.y), &len);
    if (len) PrintScreen(text, len);
    return;
}

static void PRINTER_EventHandler(Bitu param)
{
    (void)param;
	//LOG_MSG("printerevent");
	if (timeout_dirty)
    {
        // add another
		PIC_AddEvent(PRINTER_EventHandler, (float)printer_timout, 0);
		//LOG_MSG("timeout renew");
		timeout_dirty = false;
	}
    else
    {
		timeout_dirty = false;
		FormFeed(true);
	}
}

// PIC owns queue clocks/order; printer owns the callback's semantic identity.
void *PRINTER_EventHandler_PIC_Event = reinterpret_cast<void*>(PRINTER_EventHandler);
bool PRINTER_CheckpointEventValue(Bitu value) { return value==0; }

void PRINTER_writecontrol(Bitu port,Bitu val,Bitu iolen)
{
    (void)port;
    (void)iolen;
	//LOG_MSG("PRINTER_writecontrol CS:IP %8x:%8x",SegValue(cs),reg_eip);
	// init printer if bit 4 is switched on
	if ((val & 0x04) && defaultPrinter && (!(controlreg & 0x04)))
		defaultPrinter->resetPrinterHard();

	// data is strobed to the parallel printer on the falling edge of strobe bit
	if(!(val & 0x1) && (controlreg & 0x1)) {
		if (!defaultPrinter)
		    defaultPrinter = new CPrinter(confdpi, confwidth, confheight, confoutputDevice, confmultipageOutput);
		defaultPrinter->printChar(dataregister);
		if (!timeout_dirty)
        {
			PIC_AddEvent(PRINTER_EventHandler, (float)printer_timout, 0);
			timeout_dirty = true;
		}
	}

	controlreg = (uint8_t)val;
	if (defaultPrinter)
		defaultPrinter->setAutofeed((val & 0x02) > 0);
}

Bitu PRINTER_readcontrol(Bitu port,Bitu iolen)
{
    (void)port;
    (void)iolen;
	//LOG_MSG("PRINTER_readcontrol CS:IP %8x:%8x",SegValue(cs),reg_eip);
	// Don't create a CPrinter unless the program really wants to print
	if (!defaultPrinter)
		return 0xe0 | controlreg; //0xe8;

	return 0xe0 | (defaultPrinter->getAutofeed() ? 0x02 : 0x00) | (controlreg & 0xfd);
}

void PRINTER_Shutdown(Section* sec)
{
    (void)sec;//UNUSED

	if (defaultPrinter)
	{
		delete defaultPrinter;
		defaultPrinter = NULL;
	}
}

bool inited = false;
bool PRINTER_isInited()
{
	return inited;
}

void ResolvePath(std::string& in);
void PRINTER_Init() 
{
	Section_prop * section = static_cast<Section_prop *>(control->GetSection("printer"));
    AddExitFunction(AddExitFunctionFuncPair(PRINTER_Shutdown), true);

	// Set base address of LPT1 in the BIOS variable segment
	//real_writew(0x0040, 0x0008, LPTPORT);

	if (!section->Get_bool("printer")) return;
	document_path = section->Get_string("docpath");
	ResolvePath(document_path);
	font_path = section->Get_string("fontpath");
	ResolvePath(font_path);
	device = section->Get_string("device");
	confdpi = section->Get_int("dpi");
	confwidth = section->Get_int("width");
	confheight = section->Get_int("height");
	printer_timout = section->Get_int("timeout");
	if(!printer_timout) timeout_dirty = true; // this will lock up the timeout
	else timeout_dirty = false;
	strcpy(&confoutputDevice[0], section->Get_string("printoutput"));
	confmultipageOutput = section->Get_bool("multipage");
    const char *dbcsstr = section->Get_string("printdbcs");
    printdbcs = !strcasecmp(dbcsstr, "true")||!strcasecmp(dbcsstr, "1")?1:(!strcasecmp(dbcsstr, "false")||!strcasecmp(dbcsstr, "0")?0:-1);
	shellhide = section->Get_bool("shellhide");
	actstd = section->Get_string("openwith");
    ResolvePath(actstd);
	acterr = section->Get_string("openerror");
    ResolvePath(acterr);

	//IO_RegisterWriteHandler(LPTPORT,PRINTER_writedata,IO_MB);
	//IO_RegisterReadHandler(LPTPORT,PRINTER_readdata,IO_MB);
	
	//IO_RegisterReadHandler(LPTPORT+1,PRINTER_readstatus,IO_MB);
	//IO_RegisterWriteHandler(LPTPORT+2,PRINTER_writecontrol,IO_MB);
	//IO_RegisterReadHandler(LPTPORT+2,PRINTER_readcontrol,IO_MB);

#if defined(WIN32) && !defined(_WIN32_WINDOWS)
    if (!inited && !strcasecmp(confoutputDevice, "printer")) {
        DWORD dwNeeded = 0, dwReturned = 0;
        bool fnReturn = EnumPrinters(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, NULL, 1L, (LPBYTE)NULL, 0L, &dwNeeded, &dwReturned);        PRINTER_INFO_1* pInfo = NULL;
        if (dwNeeded > 0) pInfo = (PRINTER_INFO_1 *)HeapAlloc(GetProcessHeap(), 0L, dwNeeded);
        if (NULL != pInfo) {
            dwReturned = 0;
            fnReturn = EnumPrinters(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, NULL, 1L, (LPBYTE)pInfo, dwNeeded, &dwNeeded, &dwReturned);
        }
        if (fnReturn) {
            unsigned int devnum;
            if (1!=sscanf(device.c_str(),"%u",&devnum)) devnum=-2;
            prtlist = "Printer Device List\n-------------------------------------------------------------\n";
            for (unsigned int i=1; i < dwReturned; i++) {
                if(devnum>0&&i==devnum) device=pInfo[i].pName;
                prtlist+=(i<10?"0":"")+std::to_string(i)+" "+pInfo[i].pName+"\n";
            }
            std::istringstream in(("\n"+prtlist+"\n").c_str());
            if (in)	for (std::string line; std::getline(in, line); )
                LOG_MSG("%s", line.c_str());
        } else
            pInfo = NULL;
    }
#endif
	inited = true;
}

#endif
