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

//#include <dosbox.h>
#include "config.h"

#if C_PRINTER

#if !defined __PRINTER_H
#define __PRINTER_H

#include <string>
#include <memory>
#include <vector>

#ifdef C_LIBPNG
#include <png.h>
#endif

#include "SDL.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#if defined (WIN32)
#include <windows.h>
#include <winspool.h>
#endif

#define Z_BEST_COMPRESSION 9
#define Z_DEFAULT_STRATEGY 0

#define STYLE_PROP 0x01
#define STYLE_CONDENSED 0x02
#define STYLE_BOLD 0x04
#define STYLE_DOUBLESTRIKE 0x08
#define STYLE_DOUBLEWIDTH 0x10
#define STYLE_ITALICS 0x20
#define STYLE_UNDERLINE 0x40
#define STYLE_SUPERSCRIPT 0x80
#define STYLE_SUBSCRIPT 0x100
#define STYLE_STRIKETHROUGH 0x200
#define STYLE_OVERSCORE 0x400
#define STYLE_DOUBLEWIDTHONELINE 0x800
#define STYLE_DOUBLEHEIGHT 0x1000

#define SCORE_NONE 0x00
#define SCORE_SINGLE 0x01
#define SCORE_DOUBLE 0x02
#define SCORE_SINGLEBROKEN 0x05
#define SCORE_DOUBLEBROKEN 0x06

#define QUALITY_DRAFT 0x01
#define QUALITY_LQ 0x02

#define COLOR_BLACK 7<<5

enum Typeface
{
	roman = 0,
	sansserif,
	courier,
	prestige,
	script,
	ocrb,
	ocra,
	orator,
	orators,
	scriptc,
	romant,
	sansserifh,
	svbusaba = 30,
	svjittra = 31
};

constexpr uint16_t FS_COMMAND = 0x800;
constexpr uint16_t ESC_PAREN_COMMAND = 0x200;
constexpr uint16_t ESC_SKIP_VARIABLE = 0x101;
constexpr uint16_t ESC_BARCODE_DATA = 0x102;

class CPrinter {
public:

	CPrinter (uint16_t dpi, uint16_t width, uint16_t height, char* output, bool multipageOutput);
	virtual ~CPrinter();
	FT_Face curFont = NULL;					// The font currently used to render characters

	void getPrinterContext();

	// Process one character sent to virtual printer
	void printChar(uint8_t ch, int box = -1);

	// Hard Reset (like switching printer off and on)
	void resetPrinterHard();

	// Reload font. Must be called after changing dpi, style or cpi
	void updateFont();

	// Set Autofeed value 
	void setAutofeed(bool feed);

	// Get Autofeed value
	bool getAutofeed();

	// True if printer is unable to process more data right now (do not use printChar)
	bool isBusy();

	// True if the last sent character was received 
	bool ack();

    // Engine handshake contribution, not a complete engine snapshot. Effective
    // autofeed is independent from the outer control latch; ACK is read-to-clear.
    // Logical page pixels/palette, no SDL layout/pitch identity. Partial engine
    // contribution; parser/font/output state is composed separately.
    // Logical core composition only; page/font resources, service input history
    // and output/config must be staged by the complete engine owner separately.
    bool checkpointLogical(std::string &bytes) const;
    bool restoreLogical(const std::string &bytes, bool apply);
    // Joint detached page/font stage, not complete engine config/output state.
    // Constructed engine core only: logical state plus native page/font.
    // Output/config and shared service history are not part of this contribution.
    bool checkpointOutputConfig(std::string &bytes) const;
    bool restoreOutputConfig(const std::string &bytes, bool apply);
    // Detached restore destination: FreeType context only, no normal constructor,
    // reset/font selection/page creation/output or shared-service side effects.
    bool hasLiveOutput() const { return outputHandle != nullptr; }
    // Detached imported spools can be discarded without completing host output.
    // Never discard an unresolved external cleanup effect through replacement.
    bool canReplaceOutput() const {
        return postScriptCleanupPath.empty() && (!outputHandle || postScriptJobPrivate);
    }
    static std::unique_ptr<CPrinter> StageStateCore(const std::string &bytes);
    bool checkpointStateCore(std::string &bytes) const;
    bool restoreStateCore(const std::string &bytes, bool apply);
    bool checkpointResources(std::string &bytes) const;
    bool restoreResources(const std::string &bytes, bool apply);
    bool checkpointFont(std::string &bytes) const;
    bool checkpointFutureFonts(std::string &bytes) const;
    bool checkpointOutputJob(std::string &bytes) const;
    bool materializeOutputJob();
    int writePostScript(FILE *file,const char *format,...);
    bool restoreFutureFonts(const std::string &bytes,bool apply);
    bool restoreFont(const std::string &bytes, bool apply);
    bool checkpointTypography(std::string &bytes) const;
    bool restoreTypography(const std::string &bytes, bool apply);
    bool checkpointMapping(std::string &bytes) const;
    bool restoreMapping(const std::string &bytes, bool apply);
    bool checkpointLayout(std::string &bytes) const;
    bool restoreLayout(const std::string &bytes, bool apply);
    bool checkpointHead(std::string &bytes) const;
    bool restoreHead(const std::string &bytes, bool apply);
    bool checkpointParser(std::string &bytes) const;
    bool restoreParser(const std::string &bytes, bool apply);
    bool checkpointBitmap(std::string &bytes) const;
    bool restoreBitmap(const std::string &bytes, bool apply);
    bool checkpointPage(std::string &bytes) const;
    bool restorePage(const std::string &bytes, bool apply);
    bool checkpointHandshake(std::string &bytes) const;
    bool restoreHandshake(const std::string &bytes, bool apply);

	// Manual formfeed
	void formFeed();

	// Returns true if the current page is blank
	bool isBlank();

private:
    struct RestoreDestination {};
    explicit CPrinter(RestoreDestination);

	// used to fill the color "sub-palettes"
	void FillPalette(uint8_t redmax, uint8_t greenmax, uint8_t bluemax, uint8_t colorID,
							SDL_Palette* pal);

    // Checks if given char belongs to a command and process it. If false, the character
	// should be printed
	bool processCommandChar(uint8_t ch);

	// Resets the printer to the factory settings
	void resetPrinter();

	// Clears page. If save is true, saves the current page to a bitmap
	void newPage(bool save, bool resetx);

	// Blits the given glyph on the page surface. If add is true, the values of bitmap are
	// added to the values of the pixels in the page
	void blitGlyph(FT_Bitmap bitmap, uint16_t destx, uint16_t desty, bool add);

	// Draws an anti-aliased line from (fromx, y) to (tox, y). If broken is true, gaps are included
	void drawLine(Bitu fromx, Bitu tox, Bitu y, bool broken);

	// Setup the bitGraph structure
	void setupBitImage(uint8_t dens, uint16_t numCols);

	// Process a character that is part of bit image. Must be called iff bitGraph.remBytes > 0.
	void printBitGraph(uint8_t ch);

	// Copies the codepage mapping from the constant array to CurMap
	void selectCodepage(uint16_t cp);

	// Does actions
    void doAction(const char *fname);

	// Output current page 
	bool outputPage();

	// Prints out a byte using ASCII85 encoding (only outputs something every four bytes). When b>255, closes the ASCII85 string
	void fprintASCII85(FILE* f, uint16_t b);

	// Closes a multipage document
	void finishMultipage();

	// Returns value of the num-th pixel (counting left-right, top-down) in a safe way
	uint8_t getPixel(uint32_t num);

    std::shared_ptr<std::vector<unsigned char>> checkpointFontBytes;
    std::shared_ptr<std::vector<std::string>> checkpointFutureFontBank;
	FT_Library FTlib = nullptr;					// FreeType2 library used to render the characters

	SDL_Surface* page = nullptr;					// Surface representing the current page
	uint8_t color = 0;

	double curX = 0, curY = 0;					// Position of the print head (in inch)

	uint16_t dpi = 0;							// dpi of the page
	uint16_t ESCCmd = 0;						// ESC-command that is currently processed
	bool ESCSeen = false;						// True if last read character was an ESC (0x1B)
	bool FSSeen = false;						// True if last read character was an FS (0x1C) (IBM commands)

	uint8_t numParam = 0, neededParam = 0;		// Numbers of parameters already read/needed to process command

    uint8_t params[20] = {};					// Buffer for the read params
    uint16_t variableLength = 0;                // Length of variable command
    uint16_t variableCount = 0;                 // Bytes of variable command read
    uint16_t style = 0;						// Style of font (see STYLE_* constants)
	double cpi = 0, actcpi = 0;					// CPI value set by program and the actual one (taking in account font types)
	uint8_t score = 0;						// Score for lines (see SCORE_* constants)

	double topMargin = 0, bottomMargin = 0, rightMargin = 0, leftMargin = 0;	// Margins of the page (in inch)
	double pageWidth = 0, pageHeight = 0;								// Size of page (in inch)
	double defaultPageWidth = 0, defaultPageHeight = 0;					// Default size of page (in inch)
	double lineSpacing = 0;											// Size of one line (in inch)

    double horiztabs[32] = {};				// Stores the set horizontal tabs (in inch)
	uint8_t numHorizTabs = 0;					// Number of configured tabs

    double verttabs[16] = {};				// Stores the set vertical tabs (in inch)
	uint8_t numVertTabs = 0;					// Number of configured tabs

	uint8_t curCharTable = 0;					// Currently used char table und charset
	uint8_t printQuality = 0;					// Print quality (see QUALITY_* constants)

	Typeface LQtypeFace = (Typeface)0;				// Typeface used in LQ printing mode

	double extraIntraSpace = 0;				// Extra space between two characters (set by program, in inch)

	bool charRead = false;						// True if a character was read since the printer was last initialized
	bool autoFeed = false;						// True if a LF should automatically added after a CR
	bool printUpperContr = false;				// True if the upper command characters should be printed

	struct bitGraphicParams				// Holds information about printing bit images
	{
		uint16_t horizDens, vertDens;		// Density of image to print (in dpi)
		bool adjacent;					// Print adjacent pixels? (ignored)
		uint8_t bytesColumn;				// Bytes per column
		uint16_t remBytes;				// Bytes left to read before image is done
		uint8_t column[6];				// Bytes of the current and last column
		uint8_t readBytesColumn;			// Bytes read so far for the current column
    } bitGraph = {};

	uint8_t densk = 0, densl = 0, densy = 0, densz = 0;	// Image density modes used in ESC K/L/Y/Z commands

    uint16_t curMap[256] = {};					// Currently used ASCII => Unicode mapping
    uint16_t charTables[4] = {};				// Charactertables

	double definedUnit = 0;					// Unit used by some ESC/P2 commands (negative => use default)

	bool multipoint = false;					// If multipoint mode is enabled
	double multiPointSize = 0;				// Point size of font in multipoint mode
	double multicpi = 0;					// CPI used in multipoint mode

	double hmi = 0;							// Horizontal motion index (in inch; overrides CPI settings)

	uint8_t msb = 0;							// MSB mode
	uint16_t numPrintAsChar = 0;				// Number of bytes to print as characters (even when normally control codes)

#if defined (WIN32)
	HDC printerDC = NULL;						// Win32 printer device
#endif

    std::shared_ptr<std::string> checkpointOutputMethod; // owns restored method bytes
	char* output = NULL;						// Output method selected by user
	void* outputHandle = NULL;					// If not null, additional pages will be appended to the given handle
	bool multipageOutput = false;				// If true, all pages are combined to one file/print job etc. until the "eject page" button is pressed
	std::string postScriptJobBytes;
    bool postScriptJobTracked=false;
    bool postScriptJobPrivate=false;
    std::string postScriptCleanupPath;
    uint16_t multiPageCounter = 0;			// Current page (when printing multipages)

    uint8_t ASCII85Buffer[4] = {};				// Buffer used in ASCII85 encoding
	uint8_t ASCII85BufferPos = 0;				// Position in ASCII85 encode buffer
	uint8_t ASCII85CurCol = 0;				// Columns printed so far in the current lines
};

#endif

#endif
