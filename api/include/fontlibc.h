#ifndef EVO_FONTLIBC_H
#define EVO_FONTLIBC_H

/* CE-compatible proportional fonts, for fonts and font packs made with the CE
 * toolchain's convfont. Font packs are archive files; store one with
 * "installer/install.py --file NAME=pack.bin" or FILES in the Makefile.
 * Text goes where GraphX draws, in GraphX palette colors, so call gfx_Begin() first.
 * The CE toolchain's documentation describes the functions. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    FONTLIB_ENABLE_AUTO_WRAP = 0x01,
    FONTLIB_AUTO_CLEAR_TO_EOL = 0x02,
    FONTLIB_PRECLEAR_NEWLINE = 0x04,
    FONTLIB_AUTO_SCROLL = 0x08
} fontlib_newline_options_t;

typedef enum { FONTLIB_IGNORE_LINE_SPACING = 0x01 } fontlib_load_options_t;

typedef enum {
    FONTLIB_SERIF = 0x01,
    FONTLIB_OBLIQUE = 0x02,
    FONTLIB_ITALIC = 0x04,
    FONTLIB_MONOSPACED = 0x08
} fontlib_styles_t;

typedef enum {
    FONTLIB_THIN = 0x20,
    FONTLIB_EXTRA_LIGHT = 0x30,
    FONTLIB_LIGHT = 0x40,
    FONTLIB_SEMILIGHT = 0x60,
    FONTLIB_NORMAL = 0x80,
    FONTLIB_MEDIUM = 0x90,
    FONTLIB_SEMIBOLD = 0xA0,
    FONTLIB_BOLD = 0xC0,
    FONTLIB_EXTRA_BOLD = 0xE0,
    FONTLIB_BLACK = 0xF0
} fontlib_weights_t;

/* A font as stored. Offsets have 3 bytes, low byte first. */
typedef struct fontlib_font_t {
    uint8_t fontVersion;            /* 0 */
    uint8_t height;
    uint8_t total_glyphs;           /* 0 means 256 */
    uint8_t first_glyph;
    uint8_t widths_table[3];
    uint8_t bitmaps[3];
    uint8_t italic_space_adjust;
    uint8_t space_above, space_below;
    uint8_t weight, style;
    uint8_t cap_height, x_height, baseline_height;
} fontlib_font_t;

typedef struct fontlib_font_pack_t {
    char header[8];                 /* "FONTPACK" */
    uint8_t metadata[3];
    uint8_t fontCount;
    uint8_t font_list[][3];
} fontlib_font_pack_t;

void fontlib_SetWindowFullScreen(void);
void fontlib_SetWindow(unsigned int x_min, uint8_t y_min, unsigned int width, uint8_t height);
unsigned int fontlib_GetWindowXMin(void);
uint8_t fontlib_GetWindowYMin(void);
unsigned int fontlib_GetWindowWidth(void);
uint8_t fontlib_GetWindowHeight(void);
void fontlib_SetCursorPosition(unsigned int x, uint8_t y);
unsigned int fontlib_GetCursorX(void);
uint8_t fontlib_GetCursorY(void);
void fontlib_ShiftCursorPosition(int x, int y);
void fontlib_HomeUp(void);
void fontlib_Home(void);
#define fontlib_SetFont fontlib_LoadFont
bool fontlib_LoadFont(const fontlib_font_t *font_data, fontlib_load_options_t flags);
void fontlib_SetForegroundColor(uint8_t color);
void fontlib_SetBackgroundColor(uint8_t color);
void fontlib_SetColors(uint8_t forecolor, uint8_t backcolor);
uint8_t fontlib_GetForegroundColor(void);
uint8_t fontlib_GetBackgroundColor(void);
void fontlib_SetTransparency(bool transparency);
bool fontlib_GetTransparency(void);
void fontlib_SetLineSpacing(uint8_t space_above, uint8_t space_below);
uint8_t fontlib_GetSpaceAbove(void);
uint8_t fontlib_GetSpaceBelow(void);
void fontlib_SetItalicSpacingAdjustment(uint8_t italic_spacing_adjustment);
uint8_t fontlib_GetItalicSpacingAdjustment(void);
uint8_t fontlib_GetCurrentFontHeight(void);
bool fontlib_ValidateCodePoint(char code_point);
size_t fontlib_GetTotalGlyphs(void);
char fontlib_GetFirstGlyph(void);
void fontlib_SetNewlineCode(char code_point);
char fontlib_GetNewlineCode(void);
void fontlib_SetAlternateStopCode(char code_point);
char fontlib_GetAlternateStopCode(void);
void fontlib_SetFirstPrintableCodePoint(char code_point);
char fontlib_GetFirstPrintableCodePoint(void);
void fontlib_SetDrawIntCodePoints(char minus, char zero);
char fontlib_GetDrawIntMinus(void);
char fontlib_GetDrawIntZero(void);
uint8_t fontlib_GetGlyphWidth(char codepoint);
unsigned int fontlib_GetStringWidth(const char *str);
unsigned int fontlib_GetStringWidthL(const char *str, size_t max_characters);
char *fontlib_GetLastCharacterRead(void);
size_t fontlib_GetCharactersRemaining(void);
unsigned int fontlib_DrawGlyph(uint8_t glyph);
unsigned int fontlib_DrawString(const char *str);
unsigned int fontlib_DrawStringL(const char *str, size_t max_characters);
void fontlib_DrawInt(int n, uint8_t length);
void fontlib_DrawUInt(unsigned int n, uint8_t length);
void fontlib_ClearEOL(void);
void fontlib_ClearWindow(void);
bool fontlib_Newline(void);
void fontlib_SetNewlineOptions(uint8_t options);
uint8_t fontlib_GetNewlineOptions(void);
void fontlib_ScrollWindowDown(void);
void fontlib_ScrollWindowUp(void);
char *fontlib_GetFontPackName(const char *appvar_name);
fontlib_font_t *fontlib_GetFontByIndexRaw(const fontlib_font_pack_t *font_pack, uint8_t index);
fontlib_font_t *fontlib_GetFontByIndex(const char *font_pack_name, uint8_t index);
fontlib_font_t *fontlib_GetFontByStyleRaw(const fontlib_font_pack_t *font_pack, uint8_t size_min, uint8_t size_max, uint8_t weight_min, uint8_t weight_max, uint8_t style_bits_set, uint8_t style_bits_reset);
fontlib_font_t *fontlib_GetFontByStyle(const char *font_pack_name, uint8_t size_min, uint8_t size_max, uint8_t weight_min, uint8_t weight_max, uint8_t style_bits_set, uint8_t style_bits_reset);

#ifdef __cplusplus
}
#endif

#endif
