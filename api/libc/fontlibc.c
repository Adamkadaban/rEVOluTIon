/* CE fontlibc on the GraphX surface. The behavior follows the CE library. */
#include <evo_runtime.h>
#include <fontlibc.h>
#include <string.h>
#include "internal.h"

#define WIDTH  320u
#define HEIGHT 240u

static struct {
    const fontlib_font_t *font;
    unsigned left, top, right, bottom, x, y;
    uint8_t above, below, italic, foreground, background;
    bool transparent;
    uint8_t options, stop, first_printable, newline, minus, zero;
    const char *last;
    size_t remaining;
} fl = {
    .right = WIDTH, .bottom = HEIGHT, .background = 255,
    .options = FONTLIB_ENABLE_AUTO_WRAP | FONTLIB_AUTO_CLEAR_TO_EOL,
    .first_printable = 0x10, .newline = '\n', .minus = '-', .zero = '0'
};

static unsigned offset24(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16; }

static unsigned line_height(void) { return fl.font ? (unsigned)fl.font->height + fl.above + fl.below : 0; }

static void clear(unsigned x, unsigned y, unsigned right, unsigned height)
{
    if (x >= right) return;
    for (unsigned i = 0; i < height; i++)
        __evo_gfx_span((int)x, (int)(y + i), (int)(right - x), fl.background);
}

/* Index of a character in the font, or -1. */
static int glyph_index(char c)
{
    if (!fl.font) return -1;
    int index = (uint8_t)c - fl.font->first_glyph;
    int count = fl.font->total_glyphs ? fl.font->total_glyphs : 256;
    return index >= 0 && index < count ? index : -1;
}

static unsigned glyph_width(int index)
{
    return ((const uint8_t *)fl.font)[offset24(fl.font->widths_table) + (unsigned)index];
}

/* Draw at the cursor and move it. */
static void draw(int index)
{
    const uint8_t *base = (const uint8_t *)fl.font;
    const uint8_t *entry = base + offset24(fl.font->bitmaps) + 2 * index;
    unsigned width = glyph_width(index) < 24 ? glyph_width(index) : 24, bytes = width ? (width - 1) / 8 + 1 : 1;
    /* Rows are 24-bit numbers, of which narrow glyphs only store the high bytes. */
    const uint8_t *row = base + (uint16_t)(entry[0] | entry[1] << 8);

    if (!fl.transparent) clear(fl.x, fl.y, fl.x + width, line_height());
    for (unsigned y = 0; y < fl.font->height; y++, row += bytes)
        for (unsigned x = 0; x < width;) {
            unsigned run = 0;
            while (x + run < width && row[2 - (x + run) / 8] & (0x80u >> ((x + run) & 7))) run++;
            if (run) __evo_gfx_span((int)(fl.x + x), (int)(fl.y + fl.above + y), (int)run, fl.foreground);
            x += run + 1;
        }
    fl.x += width - fl.italic;
}

void fontlib_SetWindowFullScreen(void) { fontlib_SetWindow(0, 0, WIDTH, HEIGHT); }

void fontlib_SetWindow(unsigned int x_min, uint8_t y_min, unsigned int width, uint8_t height)
{
    fl.left = x_min;
    fl.top = y_min;
    fl.right = x_min + width;
    fl.bottom = (unsigned)y_min + height;
}

unsigned int fontlib_GetWindowXMin(void) { return fl.left; }
uint8_t fontlib_GetWindowYMin(void) { return (uint8_t)fl.top; }
unsigned int fontlib_GetWindowWidth(void) { return fl.right - fl.left; }
uint8_t fontlib_GetWindowHeight(void) { return (uint8_t)(fl.bottom - fl.top); }

void fontlib_SetCursorPosition(unsigned int x, uint8_t y) { fl.x = x; fl.y = y; }
unsigned int fontlib_GetCursorX(void) { return fl.x; }
uint8_t fontlib_GetCursorY(void) { return (uint8_t)fl.y; }
void fontlib_ShiftCursorPosition(int x, int y)
{
    fl.x = (fl.x + (unsigned)x) & 0xFFFF;
    fl.y = (fl.y + (unsigned)y) & 0xFF;
}
void fontlib_Home(void) { fl.x = fl.left; }
void fontlib_HomeUp(void) { fl.y = fl.top; fl.x = fl.left; }

bool fontlib_LoadFont(const fontlib_font_t *font, fontlib_load_options_t flags)
{
    if (!font || font->fontVersion || !font->height || font->height > 127 ||
        font->space_above > 63 || font->space_below > 63 ||
        offset24(font->widths_table) >= 0xFF00 || offset24(font->bitmaps) >= 0xFF00) return false;
    fl.font = font;
    fl.italic = font->italic_space_adjust;
    fl.above = flags & FONTLIB_IGNORE_LINE_SPACING ? 0 : font->space_above;
    fl.below = flags & FONTLIB_IGNORE_LINE_SPACING ? 0 : font->space_below;
    return true;
}

void fontlib_SetForegroundColor(uint8_t color) { fl.foreground = color; }
void fontlib_SetBackgroundColor(uint8_t color) { fl.background = color; }
void fontlib_SetColors(uint8_t forecolor, uint8_t backcolor) { fl.foreground = forecolor; fl.background = backcolor; }
uint8_t fontlib_GetForegroundColor(void) { return fl.foreground; }
uint8_t fontlib_GetBackgroundColor(void) { return fl.background; }
void fontlib_SetTransparency(bool transparency) { fl.transparent = transparency; }
bool fontlib_GetTransparency(void) { return fl.transparent; }
void fontlib_SetLineSpacing(uint8_t space_above, uint8_t space_below) { fl.above = space_above; fl.below = space_below; }
uint8_t fontlib_GetSpaceAbove(void) { return fl.above; }
uint8_t fontlib_GetSpaceBelow(void) { return fl.below; }
void fontlib_SetItalicSpacingAdjustment(uint8_t italic_spacing_adjustment) { fl.italic = italic_spacing_adjustment; }
uint8_t fontlib_GetItalicSpacingAdjustment(void) { return fl.italic; }
uint8_t fontlib_GetCurrentFontHeight(void) { return (uint8_t)line_height(); }
bool fontlib_ValidateCodePoint(char code_point) { return glyph_index(code_point) >= 0; }
size_t fontlib_GetTotalGlyphs(void) { return !fl.font ? 0 : fl.font->total_glyphs ? fl.font->total_glyphs : 256u; }
char fontlib_GetFirstGlyph(void) { return fl.font ? (char)fl.font->first_glyph : 0; }
void fontlib_SetNewlineCode(char code_point) { fl.newline = (uint8_t)code_point; }
char fontlib_GetNewlineCode(void) { return (char)fl.newline; }
void fontlib_SetAlternateStopCode(char code_point) { fl.stop = (uint8_t)code_point; }
char fontlib_GetAlternateStopCode(void) { return (char)fl.stop; }
void fontlib_SetFirstPrintableCodePoint(char code_point) { fl.first_printable = (uint8_t)code_point; }
char fontlib_GetFirstPrintableCodePoint(void) { return (char)fl.first_printable; }
void fontlib_SetDrawIntCodePoints(char minus, char zero) { fl.minus = (uint8_t)minus; fl.zero = (uint8_t)zero; }
char fontlib_GetDrawIntMinus(void) { return (char)fl.minus; }
char fontlib_GetDrawIntZero(void) { return (char)fl.zero; }
void fontlib_SetNewlineOptions(uint8_t options) { fl.options = options; }
uint8_t fontlib_GetNewlineOptions(void) { return fl.options; }
char *fontlib_GetLastCharacterRead(void) { return (char *)(uintptr_t)fl.last; }
size_t fontlib_GetCharactersRemaining(void) { return fl.remaining; }

uint8_t fontlib_GetGlyphWidth(char codepoint)
{
    int index = glyph_index(codepoint);
    return index < 0 ? 0 : (uint8_t)glyph_width(index);
}

/* The glyph of a character of a string, or -1 where the string stops. */
static int printable(char c)
{
    if (!c || (uint8_t)c < fl.first_printable || (uint8_t)c == fl.stop) return -1;
    return glyph_index(c);
}

unsigned int fontlib_GetStringWidthL(const char *str, size_t max_characters)
{
    unsigned width = 0;
    int index;
    for (; max_characters && (index = printable(*str)) >= 0; max_characters--, str++)
        width += glyph_width(index) - fl.italic;
    fl.last = str;
    fl.remaining = max_characters;
    return width ? width + fl.italic : 0;
}

unsigned int fontlib_GetStringWidth(const char *str) { return fontlib_GetStringWidthL(str, (size_t)-1); }

unsigned int fontlib_DrawGlyph(uint8_t glyph)
{
    int index = glyph_index((char)glyph);
    if (index >= 0) draw(index);
    return fl.x;
}

unsigned int fontlib_DrawStringL(const char *str, size_t max_characters)
{
    for (; max_characters; max_characters--, str++) {
        int index = printable(*str);
        if (*str && (uint8_t)*str == fl.newline && (uint8_t)*str < fl.first_printable) {
            if (fontlib_Newline()) break;
            continue;
        }
        if (index < 0) break;
        if (fl.x + glyph_width(index) > fl.right &&
            (!(fl.options & FONTLIB_ENABLE_AUTO_WRAP) || fontlib_Newline() ||
             fl.x + glyph_width(index) > fl.right)) break;
        draw(index);
    }
    fl.last = str;
    fl.remaining = max_characters;
    return fl.x;
}

unsigned int fontlib_DrawString(const char *str) { return fontlib_DrawStringL(str, (size_t)-1); }

void fontlib_DrawUInt(unsigned int n, uint8_t length)
{
    uint8_t digits[10];
    unsigned count = 0;
    do digits[count++] = (uint8_t)(n % 10); while (n /= 10);
    while (count < length && count < sizeof digits) digits[count++] = 0;
    while (count) fontlib_DrawGlyph((uint8_t)(fl.zero + digits[--count]));
}

void fontlib_DrawInt(int n, uint8_t length)
{
    if (n < 0) {
        fontlib_DrawGlyph(fl.minus);
        if (length) length--;
    }
    fontlib_DrawUInt(n < 0 ? 0u - (unsigned)n : (unsigned)n, length);
}

void fontlib_ClearEOL(void) { clear(fl.x, fl.y, fl.right, line_height()); }
void fontlib_ClearWindow(void) { clear(fl.left, fl.top, fl.right, fl.bottom - fl.top); }

/* Returns true if the window is full. */
bool fontlib_Newline(void)
{
    unsigned height = line_height();
    if (fl.options & FONTLIB_AUTO_CLEAR_TO_EOL) fontlib_ClearEOL();
    fl.x = fl.left;
    if (fl.y + 2 * height <= fl.bottom) {
        fl.y += height;
    } else if (fl.options & FONTLIB_AUTO_SCROLL) {
        fontlib_ScrollWindowDown();
    } else {
        if (fl.options & FONTLIB_ENABLE_AUTO_WRAP) fl.y = fl.top;
        return true;
    }
    if (fl.options & FONTLIB_PRECLEAR_NEWLINE) fontlib_ClearEOL();
    return false;
}

static void scroll(int down)
{
    unsigned height = line_height(), bottom = fl.bottom < HEIGHT ? fl.bottom : HEIGHT;
    unsigned right = fl.right < WIDTH ? fl.right : WIDTH;
    if (fl.left >= right || fl.top + 2 * height > bottom) return;
    __evo_gfx_span(0, 0, 0, 0);
    uint8_t *pixels = __evo_gfx_pixels();
    unsigned rows = bottom - fl.top - height;
    for (unsigned i = 0; i < rows; i++) {
        unsigned y = fl.top + (down ? i : rows - 1 - i);
        memmove(pixels + (y + (down ? 0 : height)) * WIDTH + fl.left,
                pixels + (y + (down ? height : 0)) * WIDTH + fl.left, right - fl.left);
    }
}

void fontlib_ScrollWindowDown(void) { scroll(1); }
void fontlib_ScrollWindowUp(void) { scroll(0); }

static const fontlib_font_pack_t *find_pack(const char *name)
{
    u32 size;
    const fontlib_font_pack_t *pack = evo_api()->file_find(name, &size);
    return pack && size > sizeof *pack && !memcmp(pack->header, "FONTPACK", 8) ? pack : NULL;
}

char *fontlib_GetFontPackName(const char *appvar_name)
{
    const fontlib_font_pack_t *pack = find_pack(appvar_name);
    unsigned metadata = pack ? offset24(pack->metadata) : 0;
    if (!metadata) return NULL;
    /* The name is the second field. */
    unsigned name = offset24((const uint8_t *)pack + metadata + 3);
    return name ? (char *)(uintptr_t)pack + name : NULL;
}

fontlib_font_t *fontlib_GetFontByIndexRaw(const fontlib_font_pack_t *pack, uint8_t index)
{
    if (!pack || index >= pack->fontCount) return NULL;
    return (fontlib_font_t *)((uintptr_t)pack + offset24(pack->font_list[index]));
}

fontlib_font_t *fontlib_GetFontByIndex(const char *font_pack_name, uint8_t index)
{
    return fontlib_GetFontByIndexRaw(find_pack(font_pack_name), index);
}

fontlib_font_t *fontlib_GetFontByStyleRaw(const fontlib_font_pack_t *pack, uint8_t size_min, uint8_t size_max,
                                          uint8_t weight_min, uint8_t weight_max,
                                          uint8_t style_bits_set, uint8_t style_bits_reset)
{
    fontlib_font_t *f;
    for (unsigned i = 0; (f = fontlib_GetFontByIndexRaw(pack, (uint8_t)i)) != NULL && i < 256; i++)
        if (f->height >= size_min && f->height <= size_max && f->weight >= weight_min &&
            f->weight <= weight_max && (f->style & style_bits_set) == style_bits_set &&
            !(f->style & style_bits_reset)) return f;
    return NULL;
}

fontlib_font_t *fontlib_GetFontByStyle(const char *font_pack_name, uint8_t size_min, uint8_t size_max,
                                       uint8_t weight_min, uint8_t weight_max,
                                       uint8_t style_bits_set, uint8_t style_bits_reset)
{
    return fontlib_GetFontByStyleRaw(find_pack(font_pack_name), size_min, size_max, weight_min, weight_max,
                                     style_bits_set, style_bits_reset);
}
