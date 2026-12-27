/* The CE's GraphX API: 320x240 pixels of 8-bit palette indexes. */
#ifndef EVO_GRAPHX_H
#define EVO_GRAPHX_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef EVO_UINT24_DEFINED
#define EVO_UINT24_DEFINED
typedef uint32_t uint24_t;
typedef int32_t int24_t;
#endif

#define GFX_LCD_WIDTH  320
#define GFX_LCD_HEIGHT 240

typedef enum { gfx_8bpp = 0x27 } gfx_mode_t;
typedef enum {
    gfx_tile_no_pow2 = 0, gfx_tile_2_pixel, gfx_tile_4_pixel,
    gfx_tile_8_pixel, gfx_tile_16_pixel, gfx_tile_32_pixel,
    gfx_tile_64_pixel, gfx_tile_128_pixel
} gfx_tilemap_type_t;
typedef enum { gfx_screen = 0, gfx_buffer } gfx_location_t;
typedef enum { gfx_text_clip = 1, gfx_text_noclip } gfx_text_options_t;

typedef struct gfx_sprite_t {
    uint8_t width;
    uint8_t height;
    uint8_t data[];
} gfx_sprite_t;

/* Sprite with run-length encoded transparency. */
typedef struct gfx_rletsprite_t {
    uint8_t width;
    uint8_t height;
    uint8_t data[];
} gfx_rletsprite_t;

typedef struct gfx_point_t { int x, y; } gfx_point_t;
typedef struct gfx_region_t { int xmin, ymin, xmax, ymax; } gfx_region_t;

typedef struct gfx_tilemap_t {
    uint8_t *map;
    gfx_sprite_t **tiles;
    uint8_t tile_height;
    uint8_t tile_width;
    uint8_t draw_height;
    uint8_t draw_width;
    uint8_t type_height;
    uint8_t type_width;
    uint8_t height;
    uint8_t width;
    uint8_t y_loc;
    uint24_t x_loc;
} gfx_tilemap_t;

/* 256 entries in 1555 format (bit 15 = low green bit). Changes also apply to what is
 * already on the screen. */
extern uint16_t gfx_palette[256];

/* Direct access: 320 bytes per row. gfx_vbuffer[y][x] is what the program draws on now.
 * gfx_vram is the memory of both images. */
#define gfx_vbuffer (*__evo_gfx_get_vbuffer())
#define gfx_vram __evo_gfx_get_vram()
uint8_t (*__evo_gfx_get_vbuffer(void))[GFX_LCD_HEIGHT][GFX_LCD_WIDTH];
uint8_t *__evo_gfx_get_vram(void);

/* GraphX has the whole screen between these two. AppAPI drawing and printf() would be
 * overwritten the next time that GraphX shows the screen. */
void gfx_Begin(void);
void gfx_End(void);

gfx_sprite_t *gfx_AllocSprite(uint8_t width, uint8_t height,
                              void *(*malloc_routine)(size_t));
#define gfx_MallocSprite(width, height) gfx_AllocSprite(width, height, malloc)
#define gfx_UninitedSprite(name, width, height) \
    uint8_t name##_data[2 + (width) * (height)]; \
    gfx_sprite_t *name = (gfx_sprite_t *)name##_data
#define gfx_TempSprite(name, width, height) \
    uint8_t name##_data[2 + (width) * (height)] = { (width), (height) }; \
    gfx_sprite_t *name = (gfx_sprite_t *)name##_data

uint8_t gfx_SetColor(uint8_t index);
uint8_t gfx_SetTransparentColor(uint8_t index);
void gfx_SetDefaultPalette(gfx_mode_t mode);
void gfx_SetPalette(const void *palette, uint24_t size, uint8_t offset);
void gfx_ZeroScreen(void);

void gfx_SetPixel(uint24_t x, uint8_t y);
uint8_t gfx_GetPixel(uint24_t x, uint8_t y);
void gfx_FillScreen(uint8_t index);
void gfx_FillRectangle(int x, int y, int w, int h);
void gfx_FillRectangle_NoClip(uint24_t x, uint8_t y, uint24_t w, uint8_t h);
void gfx_Rectangle(int x, int y, int w, int h);
void gfx_Rectangle_NoClip(uint24_t x, uint8_t y, uint24_t w, uint8_t h);
void gfx_HorizLine(int x, int y, int len);
void gfx_HorizLine_NoClip(uint24_t x, uint8_t y, uint24_t len);
void gfx_VertLine(int x, int y, int len);
void gfx_VertLine_NoClip(uint24_t x, uint8_t y, uint24_t len);
void gfx_Line(int x0, int y0, int x1, int y1);
void gfx_Line_NoClip(uint24_t x0, uint8_t y0, uint24_t x1, uint8_t y1);
void gfx_Circle(int x, int y, int radius);
void gfx_Circle_NoClip(uint24_t x, uint24_t y, uint8_t radius);
void gfx_FillCircle(int x, int y, int radius);
void gfx_FillCircle_NoClip(uint24_t x, uint24_t y, uint8_t radius);
void gfx_FillTriangle(int x0, int y0, int x1, int y1, int x2, int y2);
void gfx_FillTriangle_NoClip(uint24_t x0, uint24_t y0, uint24_t x1,
                             uint24_t y1, uint24_t x2, uint24_t y2);

void gfx_Ellipse(int x, int y, uint24_t a, uint24_t b);
void gfx_Ellipse_NoClip(uint24_t x, uint24_t y, uint8_t a, uint8_t b);
void gfx_FillEllipse(int x, int y, uint24_t a, uint24_t b);
void gfx_FillEllipse_NoClip(uint24_t x, uint24_t y, uint8_t a, uint8_t b);
void gfx_Polygon(const int *points, unsigned num_points);
void gfx_Polygon_NoClip(const int *points, unsigned num_points);
void gfx_FloodFill(uint24_t x, uint8_t y, uint8_t color);

/* Move the contents of the clip region. */
void gfx_ShiftDown(uint8_t pixels);
void gfx_ShiftUp(uint8_t pixels);
void gfx_ShiftLeft(uint24_t pixels);
void gfx_ShiftRight(uint24_t pixels);

#define gfx_CheckRectangleHotspot(x0, y0, w0, h0, x1, y1, w1, h1) \
    (((x1) < ((x0) + (w0))) && (((x1) + (w1)) > (x0)) && \
     ((y1) < ((y0) + (h0))) && (((y1) + (h1)) > (y0)))

void gfx_SetClipRegion(int xmin, int ymin, int xmax, int ymax);
bool gfx_GetClipRegion(gfx_region_t *region);

/* The screen and the buffer are separate, as on the CE. What is drawn to the screen
 * appears when the program reads a key or waits, and at least every 40 ms or so if it
 * keeps drawing. gfx_SwapDraw() swaps at most 60 times per second. */
void gfx_SetDraw(uint8_t location);
uint8_t gfx_GetDraw(void);
void gfx_SwapDraw(void);
void gfx_Wait(void);
void gfx_Blit(gfx_location_t src);
void gfx_BlitLines(gfx_location_t src, uint8_t y_loc, uint8_t num_lines);
void gfx_BlitRectangle(gfx_location_t src, uint24_t x, uint8_t y,
                       uint24_t width, uint8_t height);
void gfx_CopyRectangle(gfx_location_t src, gfx_location_t dst, uint24_t src_x, uint8_t src_y,
                       uint24_t dst_x, uint8_t dst_y, uint24_t width, uint8_t height);
#define gfx_BlitArea gfx_BlitRectangle
#define gfx_SetDrawBuffer() gfx_SetDraw(gfx_buffer)
#define gfx_SetDrawScreen() gfx_SetDraw(gfx_screen)
#define gfx_BlitScreen()    gfx_Blit(gfx_screen)
#define gfx_BlitBuffer()    gfx_Blit(gfx_buffer)

void gfx_Sprite(const gfx_sprite_t *sprite, int x, int y);
void gfx_Sprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y);
void gfx_TransparentSprite(const gfx_sprite_t *sprite, int x, int y);
void gfx_TransparentSprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y);
void gfx_ScaledSprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y,
                             uint8_t width_scale, uint8_t height_scale);
void gfx_ScaledTransparentSprite_NoClip(const gfx_sprite_t *sprite,
                                        uint24_t x, uint8_t y,
                                        uint8_t width_scale, uint8_t height_scale);
gfx_sprite_t *gfx_GetSprite(gfx_sprite_t *sprite_buffer, int x, int y);
gfx_sprite_t *gfx_FlipSpriteX(const gfx_sprite_t *__restrict sprite_in,
                              gfx_sprite_t *__restrict sprite_out);
gfx_sprite_t *gfx_FlipSpriteY(const gfx_sprite_t *__restrict sprite_in,
                              gfx_sprite_t *__restrict sprite_out);

#define gfx_GetSprite_NoClip(sprite_buffer, x, y) gfx_GetSprite((sprite_buffer), (x), (y))
gfx_sprite_t *gfx_RotateSpriteC(const gfx_sprite_t *__restrict sprite_in,
                                gfx_sprite_t *__restrict sprite_out);
gfx_sprite_t *gfx_RotateSpriteCC(const gfx_sprite_t *__restrict sprite_in,
                                 gfx_sprite_t *__restrict sprite_out);
gfx_sprite_t *gfx_RotateSpriteHalf(const gfx_sprite_t *__restrict sprite_in,
                                   gfx_sprite_t *__restrict sprite_out);
gfx_sprite_t *gfx_ScaleSprite(const gfx_sprite_t *__restrict sprite_in,
                              gfx_sprite_t *__restrict sprite_out);

/* Square sprites only. Angles are in 1/256 turns and a scale of 64 is 100%.
 * The drawing functions return the size of the result. */
gfx_sprite_t *gfx_RotateScaleSprite(const gfx_sprite_t *__restrict sprite_in,
                                    gfx_sprite_t *__restrict sprite_out,
                                    uint8_t angle, uint8_t scale);
uint8_t gfx_RotatedScaledSprite(const gfx_sprite_t *sprite, int x, int y,
                                uint8_t angle, uint8_t scale);
uint8_t gfx_RotatedScaledSprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y,
                                       uint8_t angle, uint8_t scale);
uint8_t gfx_RotatedScaledTransparentSprite(const gfx_sprite_t *sprite, int x, int y,
                                           uint8_t angle, uint8_t scale);
uint8_t gfx_RotatedScaledTransparentSprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y,
                                                  uint8_t angle, uint8_t scale);
#define gfx_RotateSprite(sprite_in, sprite_out, angle) \
    gfx_RotateScaleSprite(sprite_in, sprite_out, angle, 64)
#define gfx_RotatedSprite(sprite, x, y, angle) \
    gfx_RotatedScaledSprite(sprite, x, y, angle, 64)
#define gfx_RotatedSprite_NoClip(sprite, x, y, angle) \
    gfx_RotatedScaledSprite_NoClip(sprite, x, y, angle, 64)
#define gfx_RotatedTransparentSprite(sprite, x, y, angle) \
    gfx_RotatedScaledTransparentSprite(sprite, x, y, angle, 64)
#define gfx_RotatedTransparentSprite_NoClip(sprite, x, y, angle) \
    gfx_RotatedScaledTransparentSprite_NoClip(sprite, x, y, angle, 64)

void gfx_RLETSprite(const gfx_rletsprite_t *sprite, int x, int y);
void gfx_RLETSprite_NoClip(const gfx_rletsprite_t *sprite, uint24_t x, uint8_t y);
gfx_sprite_t *gfx_ConvertFromRLETSprite(const gfx_rletsprite_t *sprite_in, gfx_sprite_t *sprite_out);
gfx_rletsprite_t *gfx_ConvertToRLETSprite(const gfx_sprite_t *sprite_in, gfx_rletsprite_t *sprite_out);
gfx_rletsprite_t *gfx_ConvertToNewRLETSprite(const gfx_sprite_t *sprite_in,
                                             void *(*malloc_routine)(size_t));
#define gfx_ConvertMallocRLETSprite(sprite_in) gfx_ConvertToNewRLETSprite(sprite_in, malloc)
#define gfx_AllocRLETSprite(data_size, malloc_routine) \
    ((gfx_rletsprite_t *)(malloc_routine)(2 + (data_size)))
#define gfx_MallocRLETSprite(data_size) gfx_AllocRLETSprite(data_size, malloc)
#define gfx_UninitedRLETSprite(name, data_size) \
    uint8_t name##_data[2 + (data_size)]; \
    gfx_rletsprite_t *name = (gfx_rletsprite_t *)name##_data

/* Size of a ZX7-compressed sprite once decompressed. */
#define gfx_GetZX7SpriteWidth(zx7_sprite)  (((const uint8_t *)(zx7_sprite))[0])
#define gfx_GetZX7SpriteHeight(zx7_sprite) \
    (((const uint8_t *)(zx7_sprite))[((const uint8_t *)(zx7_sprite))[1] & 0x80 ? 0 : 2])
#define gfx_GetZX7SpriteSize(zx7_sprite) \
    (2 + gfx_GetZX7SpriteWidth(zx7_sprite) * gfx_GetZX7SpriteHeight(zx7_sprite))

void gfx_Tilemap(const gfx_tilemap_t *tilemap, uint24_t x_offset, uint24_t y_offset);
void gfx_Tilemap_NoClip(const gfx_tilemap_t *tilemap, uint24_t x_offset, uint24_t y_offset);
void gfx_TransparentTilemap(const gfx_tilemap_t *tilemap, uint24_t x_offset, uint24_t y_offset);
void gfx_TransparentTilemap_NoClip(const gfx_tilemap_t *tilemap,
                                   uint24_t x_offset, uint24_t y_offset);
uint8_t *gfx_TilePtr(const gfx_tilemap_t *tilemap, uint24_t x_offset, uint24_t y_offset);
uint8_t *gfx_TilePtrMapped(const gfx_tilemap_t *tilemap, uint8_t col, uint8_t row);
#define gfx_SetTile(tilemap, x_offset, y_offset, value) \
    (*(gfx_TilePtr((tilemap), (x_offset), (y_offset))) = (uint8_t)(value))
#define gfx_GetTile(tilemap, x_offset, y_offset) \
    (*(gfx_TilePtr((tilemap), (x_offset), (y_offset))))
#define gfx_SetTileMapped(tilemap, col, row, value) \
    (*(gfx_TilePtrMapped((tilemap), (col), (row))) = (uint8_t)(value))
#define gfx_GetTileMapped(tilemap, col, row) \
    (*(gfx_TilePtrMapped((tilemap), (col), (row))))

void gfx_SetTextScale(uint8_t width_scale, uint8_t height_scale);
void gfx_PrintChar(const char c);
void gfx_PrintInt(int n, uint8_t length);
void gfx_PrintUInt(unsigned int n, uint8_t length);
void gfx_PrintString(const char *string);
void gfx_PrintStringXY(const char *string, int x, int y);
int gfx_GetTextX(void);
int gfx_GetTextY(void);
void gfx_SetTextXY(int x, int y);
void gfx_SetTextConfig(uint8_t config);
uint8_t gfx_SetTextFGColor(uint8_t color);
uint8_t gfx_SetTextBGColor(uint8_t color);
uint8_t gfx_SetTextTransparentColor(uint8_t color);
/* The character as an 8x8 sprite, valid until the next call. */
gfx_sprite_t *gfx_GetSpriteChar(char c);
unsigned int gfx_GetStringWidth(const char *string);
unsigned int gfx_GetCharWidth(const char c);
/* Fonts have 8 bytes per character, one per row. NULL is the built-in font. */
uint8_t *gfx_SetFontData(const uint8_t *data);
uint8_t *gfx_SetCharData(uint8_t index, const uint8_t *data);
void gfx_SetFontSpacing(const uint8_t *spacing);
uint8_t gfx_SetFontHeight(uint8_t height);
void gfx_SetMonospaceFont(uint8_t spacing);

uint16_t gfx_Darken(uint16_t color, uint8_t amount);
uint16_t gfx_Lighten(uint16_t color, uint8_t amount);
/* Indexes of the default palette. */
#define gfx_black  0x00
#define gfx_red    0xE0
#define gfx_orange 0xE3
#define gfx_green  0x03
#define gfx_blue   0x10
#define gfx_purple 0x50
#define gfx_yellow 0xE7
#define gfx_pink   0xF0
#define gfx_white  0xFF
typedef gfx_sprite_t gfx_image_t;

#define gfx_RGBTo1555(r, g, b) \
    ((uint16_t)(((((r) & 255) >> 3) << 10) | ((((g) & 255) >> 3) << 5) | (((b) & 255) >> 3)))

#ifdef __cplusplus
}
#endif

#endif
