/* The CE's GraphX. Drawing works on palette indexes; the colors are looked up when the
 * screen is shown. */
#include <graphx.h>
#include <evo_runtime.h>
#include <string.h>
#include <stdlib.h>
#include "internal.h"
#include "../evo_lib.h"

uint16_t gfx_palette[256];

static struct {
    AppAPI *api;
    uint8_t active, fresh, calls;
    int first, end;
    u32 shown_at, swap_at, swaps;
    uint8_t color, transparent;
    int xmin, ymin, xmax, ymax;
    uint8_t draw;
    uint8_t text_fg, text_bg, text_transp;
    uint8_t text_sx, text_sy, text_clip, text_mono, text_height;
    int text_x, text_y;
    const uint8_t *font_data, *font_spacing;
    uint8_t *own_font;          /* from gfx_SetCharData(), 8 bytes per character */
} gx;

/* As on the CE there are two images of palette indexes. One is the screen and one the
 * buffer, and gfx_SwapDraw() exchanges their roles. */
#define SIZE (GFX_LCD_WIDTH * GFX_LCD_HEIGHT)
typedef uint8_t image_t[GFX_LCD_HEIGHT][GFX_LCD_WIDTH];

static uint8_t vram[2 * SIZE] __attribute__((aligned(4)));
static uint8_t direct;                  /* the program writes to the screen itself */
static image_t *drawn = (image_t *)vram, *screen = (image_t *)vram, *buffer = (image_t *)(vram + SIZE);

static inline uint8_t *fb(void) { return &(*drawn)[0][0]; }
uint8_t *__evo_gfx_pixels(void) { return fb(); }

uint8_t *__evo_gfx_get_vram(void)
{
    direct = 1;
    return vram;
}
image_t *__evo_gfx_get_vbuffer(void)
{
    if (drawn == screen) direct = 1;
    return drawn;
}

/* Rows of the screen that changed since they were last shown. */
static void touch(int first, int end)
{
    if (first < gx.first) gx.first = first;
    if (end > gx.end) gx.end = end;
}

/* Show what changed. A CE shows everything at once; here it happens in functions that
 * swap, blit, wait or read keys, and now and then while a program draws. */
static void show_screen(void)
{
    static uint16_t shown[256], colors[256];
    if (!gx.active) return;
    if (gx.fresh || memcmp(shown, gfx_palette, sizeof shown)) {
        memcpy(shown, gfx_palette, sizeof shown);
        for (unsigned i = 0; i < 256; i++) {
            unsigned c = shown[i];
            colors[i] = (uint16_t)((c & 0x7FE0) << 1 | c >> 15 << 5 | (c & 0x1F));
        }
        touch(0, GFX_LCD_HEIGHT);
        gx.fresh = 0;
    }
    if (direct) touch(0, GFX_LCD_HEIGHT);
    int first = gx.first, rows = gx.end - first;
    gx.first = GFX_LCD_HEIGHT;
    gx.end = 0;
    gx.shown_at = gx.api->ticks();
    if (rows <= 0) return;
    fb_blit8(gx.api, 0, first, GFX_LCD_WIDTH, rows, (*screen)[first], GFX_LCD_WIDTH, colors);
    evo_present_rows(gx.api, (u32)first, (u32)rows);
}

/* Every function that draws starts with this. */
static void ensure(void)
{
    if (!gx.active) gfx_Begin();
    if (drawn != screen) return;
    if (!(++gx.calls & 63) && gx.api->ticks() - gx.shown_at > 40) show_screen();
    touch(0, GFX_LCD_HEIGHT);
}

static void default_palette(void)
{
    for (unsigned i = 0; i < 256; i++) {
        uint8_t lo = (uint8_t)(((uint8_t)((i >> 1) | (i << 7)) ^ i) & 0xE0u) ^ (uint8_t)i;
        uint8_t hi = (uint8_t)((((i >> 5) & 1u) << 7) | (i >> 1));
        gfx_palette[i] = (uint16_t)(lo | ((uint16_t)hi << 8));
    }
}

void gfx_Begin(void)
{
    gx.api = evo_api();
    gx.active = 1;
    __evo_show_screen = show_screen;
    gx.color = 0;
    gx.transparent = 0;
    gx.xmin = 0; gx.ymin = 0; gx.xmax = GFX_LCD_WIDTH; gx.ymax = GFX_LCD_HEIGHT;
    screen = (image_t *)vram;
    buffer = (image_t *)(vram + SIZE);
    memset(vram, 255, sizeof vram);
    direct = 0;
    gx.fresh = 1;
    gfx_SetDraw(gfx_screen);
    gx.text_fg = 0; gx.text_bg = 255; gx.text_transp = 255;
    gx.text_sx = 1; gx.text_sy = 1; gx.text_clip = 0;
    gx.text_x = 0; gx.text_y = 0;
    gx.font_data = NULL; gx.font_spacing = NULL;
    gx.text_mono = 0; gx.text_height = 8;
    default_palette();
}

void gfx_End(void)
{
    if (!gx.active) return;
    show_screen();
    gx.active = 0;
    gx.api->clear(0xFFFF);
    gx.api->present();
}

void gfx_SetDefaultPalette(gfx_mode_t mode)
{
    (void)mode;
    default_palette();
}

void gfx_SetPalette(const void *palette, uint24_t size, uint8_t offset)
{
    const uint8_t *p = palette;
    unsigned count = (unsigned)(size / 2u);
    if (count > 256u - offset) count = 256u - offset;
    for (unsigned i = 0; i < count; i++)
        gfx_palette[offset + i] = (uint16_t)(p[2*i] | ((uint16_t)p[2*i+1] << 8));
}

uint8_t gfx_SetColor(uint8_t index)
{
    uint8_t old = gx.color;
    gx.color = index;
    return old;
}

uint8_t gfx_SetTransparentColor(uint8_t index)
{
    uint8_t old = gx.transparent;
    gx.transparent = index;
    return old;
}

static void fill_span(int x, int y, int w, uint8_t c, int use_clip)
{
    if (w <= 0) return;
    int x0 = x, x1 = x + w;
    int y0 = y, y1 = y + 1;
    if (use_clip) {
        if (x0 < gx.xmin) x0 = gx.xmin;
        if (x1 > gx.xmax) x1 = gx.xmax;
        if (y0 < gx.ymin) y0 = gx.ymin;
        if (y1 > gx.ymax) y1 = gx.ymax;
    }
    if (x0 < 0) x0 = 0;
    if (x1 > GFX_LCD_WIDTH) x1 = GFX_LCD_WIDTH;
    if (y0 < 0) y0 = 0;
    if (y1 > GFX_LCD_HEIGHT) y1 = GFX_LCD_HEIGHT;
    if (x0 >= x1 || y0 >= y1) return;
    uint8_t *p = fb();
    for (int yy = y0; yy < y1; yy++) {
        memset(p + yy * GFX_LCD_WIDTH + x0, c, (size_t)(x1 - x0));
    }
}

void __evo_gfx_span(int x, int y, int width, uint8_t color)
{
    ensure();
    fill_span(x, y, width, color, 0);
}

void gfx_FillScreen(uint8_t index)
{
    ensure();
    memset(fb(), index, SIZE);
}

void gfx_ZeroScreen(void)
{
    ensure();
    memset(fb(), 0, SIZE);
}

void gfx_SetPixel(uint24_t x, uint8_t y)
{
    ensure();
    if (x >= GFX_LCD_WIDTH || y >= GFX_LCD_HEIGHT) return;
    fb()[y * GFX_LCD_WIDTH + x] = gx.color;
}

uint8_t gfx_GetPixel(uint24_t x, uint8_t y)
{
    return x < GFX_LCD_WIDTH && y < GFX_LCD_HEIGHT ? (*drawn)[y][x] : 0;
}

void gfx_FillRectangle(int x, int y, int w, int h)
{
    ensure();
    fill_span(x, y, w, gx.color, 1);
    for (int yy = y + 1; yy < y + h; yy++) fill_span(x, yy, w, gx.color, 1);
}

void gfx_FillRectangle_NoClip(uint24_t x, uint8_t y, uint24_t w, uint8_t h)
{
    ensure();
    uint8_t c = gx.color;
    for (int yy = 0; yy < (int)h; yy++) fill_span((int)x, (int)y + yy, (int)w, c, 0);
}

void gfx_HorizLine(int x, int y, int len)
{
    ensure();
    fill_span(x, y, len, gx.color, 1);
}

void gfx_HorizLine_NoClip(uint24_t x, uint8_t y, uint24_t len)
{
    ensure();
    fill_span((int)x, (int)y, (int)len, gx.color, 0);
}

void gfx_VertLine(int x, int y, int len)
{
    ensure();
    uint8_t c = gx.color;
    for (int yy = y; yy < y + len; yy++) fill_span(x, yy, 1, c, 1);
}

void gfx_VertLine_NoClip(uint24_t x, uint8_t y, uint24_t len)
{
    ensure();
    uint8_t c = gx.color;
    for (unsigned yy = 0; yy < len; yy++) fill_span((int)x, (int)y + (int)yy, 1, c, 0);
}

void gfx_Rectangle(int x, int y, int w, int h)
{
    gfx_HorizLine(x, y, w);
    gfx_HorizLine(x, y + h - 1, w);
    gfx_VertLine(x, y, h);
    gfx_VertLine(x + w - 1, y, h);
}

void gfx_Rectangle_NoClip(uint24_t x, uint8_t y, uint24_t w, uint8_t h)
{
    gfx_HorizLine_NoClip(x, y, w);
    gfx_HorizLine_NoClip(x, (uint8_t)(y + h - 1u), w);
    gfx_VertLine_NoClip(x, y, h);
    gfx_VertLine_NoClip(x + w - 1u, y, h);
}

static void line_impl(int x0, int y0, int x1, int y1, int use_clip)
{
    int dx = x1 - x0, sx = dx < 0 ? -1 : 1;
    if (dx < 0) dx = -dx;
    int dy = y1 - y0, sy = dy < 0 ? -1 : 1;
    if (dy < 0) dy = -dy;
    int err = (dx > dy ? dx : -dy) / 2;
    uint8_t c = gx.color;
    for (;;) {
        int inside = x0 >= 0 && x0 < GFX_LCD_WIDTH && y0 >= 0 && y0 < GFX_LCD_HEIGHT;
        if (use_clip) inside = inside && x0 >= gx.xmin && x0 < gx.xmax &&
                                  y0 >= gx.ymin && y0 < gx.ymax;
        if (inside) fb()[y0 * GFX_LCD_WIDTH + x0] = c;
        if (x0 == x1 && y0 == y1) break;
        int e2 = err;
        if (e2 > -dx) { err -= dy; x0 += sx; }
        if (e2 < dy) { err += dx; y0 += sy; }
    }
}

void gfx_Line(int x0, int y0, int x1, int y1)
{
    ensure(); line_impl(x0, y0, x1, y1, 1);
}

void gfx_Line_NoClip(uint24_t x0, uint8_t y0, uint24_t x1, uint8_t y1)
{
    ensure(); line_impl((int)x0, (int)y0, (int)x1, (int)y1, 0);
}

static void circle_impl(int cx, int cy, int r, int filled, int use_clip)
{
    ensure();
    uint8_t c = gx.color;
    int px = 0, py = r, d = 3 - 2 * r;
    while (py >= px) {
        if (filled) {
            fill_span(cx - px, cy - py, 2 * px + 1, c, use_clip);
            fill_span(cx - px, cy + py, 2 * px + 1, c, use_clip);
            fill_span(cx - py, cy - px, 2 * py + 1, c, use_clip);
            fill_span(cx - py, cy + px, 2 * py + 1, c, use_clip);
        } else {
            const int xs[8] = { px, py, py, px, -px, -py, -py, -px };
            const int ys[8] = { py, px, -px, -py, -py, -px, px, py };
            for (int i = 0; i < 8; i++) {
                int xx = cx + xs[i], yy = cy + ys[i];
                int inside = xx >= 0 && xx < GFX_LCD_WIDTH &&
                             yy >= 0 && yy < GFX_LCD_HEIGHT;
                if (use_clip)
                    inside = inside && xx >= gx.xmin && xx < gx.xmax &&
                                     yy >= gx.ymin && yy < gx.ymax;
                if (inside) fb()[yy * GFX_LCD_WIDTH + xx] = c;
            }
        }
        if (d < 0) d += 4 * px++ + 6;
        else d += 4 * (px++ - py--) + 10;
    }
}

void gfx_Circle(int x, int y, int radius) { circle_impl(x, y, radius, 0, 1); }

void gfx_Circle_NoClip(uint24_t x, uint24_t y, uint8_t radius)
{
    circle_impl((int)x, (int)y, radius, 0, 0);
}

void gfx_FillCircle(int x, int y, int radius) { circle_impl(x, y, radius, 1, 1); }

void gfx_FillCircle_NoClip(uint24_t x, uint24_t y, uint8_t radius)
{
    circle_impl((int)x, (int)y, radius, 1, 0);
}

static void tri_impl(int x0, int y0, int x1, int y1, int x2, int y2, int use_clip)
{
    ensure();
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    if (y1 > y2) { int t = y1; y1 = y2; y2 = t; t = x1; x1 = x2; x2 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; t = x0; x0 = x1; x1 = t; }
    int total = y2 - y0;
    if (total <= 0) return;
    uint8_t c = gx.color;
    /* Scanline using integer edge interpolation, avoiding division by zero. */
    for (int y = y0; y <= y2; y++) {
        int xa, xb;
        if (y < y1) {
            xa = (y1 == y0) ? x0 : x0 + (x1 - x0) * (y - y0) / (y1 - y0);
            xb = (y2 == y0) ? x0 : x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        } else {
            xa = (y2 == y1) ? x1 : x1 + (x2 - x1) * (y - y1) / (y2 - y1);
            xb = (y2 == y0) ? x0 : x0 + (x2 - x0) * (y - y0) / (y2 - y0);
        }
        if (xa > xb) { int t = xa; xa = xb; xb = t; }
        fill_span(xa, y, xb - xa + 1, c, use_clip);
    }
}

void gfx_FillTriangle(int x0, int y0, int x1, int y1, int x2, int y2)
{
    tri_impl(x0, y0, x1, y1, x2, y2, 1);
}

void gfx_FillTriangle_NoClip(uint24_t x0, uint24_t y0, uint24_t x1,
                             uint24_t y1, uint24_t x2, uint24_t y2)
{
    tri_impl((int)x0, (int)y0, (int)x1, (int)y1, (int)x2, (int)y2, 0);
}

void gfx_SetClipRegion(int xmin, int ymin, int xmax, int ymax)
{
    gx.xmin = xmin < 0 ? 0 : (xmin > GFX_LCD_WIDTH ? GFX_LCD_WIDTH : xmin);
    gx.ymin = ymin < 0 ? 0 : (ymin > GFX_LCD_HEIGHT ? GFX_LCD_HEIGHT : ymin);
    gx.xmax = xmax < 0 ? 0 : (xmax > GFX_LCD_WIDTH ? GFX_LCD_WIDTH : xmax);
    gx.ymax = ymax < 0 ? 0 : (ymax > GFX_LCD_HEIGHT ? GFX_LCD_HEIGHT : ymax);
}

bool gfx_GetClipRegion(gfx_region_t *region)
{
    if (!region) return false;
    ensure();
    if (region->xmin < gx.xmin) region->xmin = gx.xmin;
    if (region->ymin < gx.ymin) region->ymin = gx.ymin;
    if (region->xmax > gx.xmax) region->xmax = gx.xmax;
    if (region->ymax > gx.ymax) region->ymax = gx.ymax;
    return region->xmin < region->xmax && region->ymin < region->ymax;
}

void gfx_SetDraw(uint8_t location)
{
    gx.draw = location;
    drawn = location == gfx_screen ? screen : buffer;
}
uint8_t gfx_GetDraw(void) { return gx.draw; }
void gfx_Wait(void) { }

void gfx_SwapDraw(void)
{
    if (!gx.active) gfx_Begin();
    image_t *next = buffer;
    buffer = screen;
    screen = next;
    gfx_SetDraw(gx.draw);
    /* The CE swaps at most once per frame, and its games are timed by that. */
    u32 now = gx.api->ticks(), early = gx.swap_at - now;
    if (early - 1 < 17) { gx.api->delay_ms(early); now += early; }
    gx.swap_at = now + 16 + (gx.swaps++ % 3 != 0);
    touch(0, GFX_LCD_HEIGHT);
    show_screen();
}

/* Copy between or within the images, and show it if the screen changed. */
void gfx_CopyRectangle(gfx_location_t src, gfx_location_t dst, uint24_t src_x, uint8_t src_y,
                       uint24_t dst_x, uint8_t dst_y, uint24_t width, uint8_t height)
{
    if (!gx.active) gfx_Begin();
    image_t *from = src == gfx_screen ? screen : buffer, *to = dst == gfx_screen ? screen : buffer;
    if (src_x + width > GFX_LCD_WIDTH || dst_x + width > GFX_LCD_WIDTH ||
        src_y + height > GFX_LCD_HEIGHT || dst_y + height > GFX_LCD_HEIGHT) return;
    for (unsigned i = 0; i < height; i++) {
        unsigned y = dst_y > src_y ? height - 1u - i : i;
        memmove(&(*to)[dst_y + y][dst_x], &(*from)[src_y + y][src_x], width);
    }
    if (dst != gfx_screen) return;
    touch(dst_y, dst_y + height);
    show_screen();
}

void gfx_BlitRectangle(gfx_location_t src, uint24_t x, uint8_t y, uint24_t width, uint8_t height)
{
    gfx_CopyRectangle(src, src == gfx_screen ? gfx_buffer : gfx_screen, x, y, x, y, width, height);
}
void gfx_BlitLines(gfx_location_t src, uint8_t y_loc, uint8_t num_lines)
{
    gfx_BlitRectangle(src, 0, y_loc, GFX_LCD_WIDTH, num_lines);
}
void gfx_Blit(gfx_location_t src) { gfx_BlitLines(src, 0, GFX_LCD_HEIGHT); }

gfx_sprite_t *gfx_AllocSprite(uint8_t width, uint8_t height,
                              void *(*malloc_routine)(size_t))
{
    size_t bytes = 2u + (size_t)width * height;
    gfx_sprite_t *s = malloc_routine(bytes);
    if (s) { s->width = width; s->height = height; }
    return s;
}

static void blit_sprite(const gfx_sprite_t *s, int x, int y, int transparent, int no_clip)
{
    ensure();
    if (!s) return;
    int w = s->width, h = s->height;
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (!no_clip) {
        if (x0 < gx.xmin) x0 = gx.xmin;
        if (y0 < gx.ymin) y0 = gx.ymin;
        if (x1 > gx.xmax) x1 = gx.xmax;
        if (y1 > gx.ymax) y1 = gx.ymax;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > GFX_LCD_WIDTH) x1 = GFX_LCD_WIDTH;
    if (y1 > GFX_LCD_HEIGHT) y1 = GFX_LCD_HEIGHT;
    uint8_t *dst = fb();
    for (int yy = y0; yy < y1; yy++) {
        const uint8_t *src = s->data + (yy - y) * w + (x0 - x);
        uint8_t *row = dst + yy * GFX_LCD_WIDTH;
        if (transparent < 0) {
            if (x0 < x1) memcpy(row + x0, src, (size_t)(x1 - x0));
            continue;
        }
        for (int xx = x0; xx < x1; xx++, src++) if (*src != transparent) row[xx] = *src;
    }
}

void gfx_Sprite(const gfx_sprite_t *sprite, int x, int y) { blit_sprite(sprite, x, y, -1, 0); }
void gfx_Sprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y) { blit_sprite(sprite, (int)x, y, -1, 1); }
void gfx_TransparentSprite(const gfx_sprite_t *sprite, int x, int y) { blit_sprite(sprite, x, y, gx.transparent, 0); }
void gfx_TransparentSprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y) { blit_sprite(sprite, (int)x, y, gx.transparent, 1); }

void gfx_ScaledSprite_NoClip(const gfx_sprite_t *sprite, uint24_t x, uint8_t y,
                             uint8_t width_scale, uint8_t height_scale)
{
    ensure();
    if (!sprite || !width_scale || !height_scale) return;
    for (int sy = 0; sy < sprite->height; sy++)
        for (int sx = 0; sx < sprite->width; sx++) {
            uint8_t v = sprite->data[sy * sprite->width + sx];
            for (int dy = 0; dy < height_scale; dy++)
                for (int dx = 0; dx < width_scale; dx++) {
                    int px = (int)x + sx * width_scale + dx;
                    int py = (int)y + sy * height_scale + dy;
                    if (px < GFX_LCD_WIDTH && py < GFX_LCD_HEIGHT)
                        fb()[py * GFX_LCD_WIDTH + px] = v;
                }
        }
}

void gfx_ScaledTransparentSprite_NoClip(const gfx_sprite_t *sprite,
                                        uint24_t x, uint8_t y,
                                        uint8_t width_scale, uint8_t height_scale)
{
    ensure();
    if (!sprite || !width_scale || !height_scale) return;
    for (int sy = 0; sy < sprite->height; sy++)
        for (int sx = 0; sx < sprite->width; sx++) {
            uint8_t v = sprite->data[sy * sprite->width + sx];
            if (v == gx.transparent) continue;
            for (int dy = 0; dy < height_scale; dy++)
                for (int dx = 0; dx < width_scale; dx++) {
                    int px = (int)x + sx * width_scale + dx;
                    int py = (int)y + sy * height_scale + dy;
                    if (px < GFX_LCD_WIDTH && py < GFX_LCD_HEIGHT)
                        fb()[py * GFX_LCD_WIDTH + px] = v;
                }
        }
}

gfx_sprite_t *gfx_GetSprite(gfx_sprite_t *sprite_buffer, int x, int y)
{
    ensure();
    if (!sprite_buffer) return NULL;
    for (int yy = 0; yy < sprite_buffer->height; yy++)
        for (int xx = 0; xx < sprite_buffer->width; xx++)
            sprite_buffer->data[yy * sprite_buffer->width + xx] =
                gfx_GetPixel((uint24_t)(x + xx), (uint8_t)(y + yy));
    return sprite_buffer;
}

gfx_sprite_t *gfx_FlipSpriteX(const gfx_sprite_t *__restrict in,
                              gfx_sprite_t *__restrict out)
{
    if (!in || !out) return NULL;
    out->width = in->width; out->height = in->height;
    for (int y = 0; y < in->height; y++)
        for (int x = 0; x < in->width; x++)
            out->data[y * in->width + x] = in->data[y * in->width + (in->width - 1 - x)];
    return out;
}

gfx_sprite_t *gfx_FlipSpriteY(const gfx_sprite_t *__restrict in,
                              gfx_sprite_t *__restrict out)
{
    if (!in || !out) return NULL;
    out->width = in->width; out->height = in->height;
    for (int y = 0; y < in->height; y++)
        memcpy(out->data + y * in->width, in->data + (in->height - 1 - y) * in->width, in->width);
    return out;
}

uint8_t *gfx_TilePtrMapped(const gfx_tilemap_t *tm, uint8_t col, uint8_t row)
{
    if (!tm || !tm->map || col >= tm->width || row >= tm->height) return NULL;
    return tm->map + (size_t)row * tm->width + col;
}

uint8_t *gfx_TilePtr(const gfx_tilemap_t *tm, uint24_t x_offset, uint24_t y_offset)
{
    if (!tm || !tm->tile_width || !tm->tile_height) return NULL;
    int col = (int)(x_offset / tm->tile_width);
    int row = (int)(y_offset / tm->tile_height);
    if (col < 0 || row < 0 || col >= tm->width || row >= tm->height) return NULL;
    return gfx_TilePtrMapped(tm, (uint8_t)col, (uint8_t)row);
}

static void tilemap_impl(const gfx_tilemap_t *tm, uint24_t x_offset, uint24_t y_offset,
                         int transparent, int no_clip)
{
    ensure();
    if (!tm || !tm->map || !tm->tiles || !tm->tile_width || !tm->tile_height) return;
    int col0 = (int)(x_offset / tm->tile_width);
    int row0 = (int)(y_offset / tm->tile_height);
    int dx = (int)(x_offset % tm->tile_width);
    int dy = (int)(y_offset % tm->tile_height);
    int xbase = (int)(tm->x_loc & 0xFFFFFFu) - dx;
    int ybase = (int)tm->y_loc - dy;
    for (int r = 0; r < tm->draw_height; r++) {
        int row = row0 + r;
        if (row < 0 || row >= tm->height) continue;
        for (int c = 0; c < tm->draw_width; c++) {
            int col = col0 + c;
            if (col < 0 || col >= tm->width) continue;
            uint8_t idx = tm->map[(size_t)row * tm->width + col];
            gfx_sprite_t *s = tm->tiles[idx];
            if (!s) continue;
            int px = xbase + c * tm->tile_width;
            int py = ybase + r * tm->tile_height;
            blit_sprite(s, px, py, transparent ? gx.transparent : -1, no_clip);
        }
    }
}

void gfx_Tilemap(const gfx_tilemap_t *tm, uint24_t xo, uint24_t yo) { tilemap_impl(tm, xo, yo, 0, 0); }
void gfx_Tilemap_NoClip(const gfx_tilemap_t *tm, uint24_t xo, uint24_t yo) { tilemap_impl(tm, xo, yo, 0, 1); }
void gfx_TransparentTilemap(const gfx_tilemap_t *tm, uint24_t xo, uint24_t yo) { tilemap_impl(tm, xo, yo, 1, 0); }
void gfx_TransparentTilemap_NoClip(const gfx_tilemap_t *tm, uint24_t xo, uint24_t yo) { tilemap_impl(tm, xo, yo, 1, 1); }

uint8_t gfx_SetTextFGColor(uint8_t color) { uint8_t old = gx.text_fg; gx.text_fg = color; return old; }
uint8_t gfx_SetTextBGColor(uint8_t color) { uint8_t old = gx.text_bg; gx.text_bg = color; return old; }
uint8_t gfx_SetTextTransparentColor(uint8_t color) { uint8_t old = gx.text_transp; gx.text_transp = color; return old; }
void gfx_SetTextScale(uint8_t width_scale, uint8_t height_scale)
{
    gx.text_sx = width_scale ? width_scale : 1;
    gx.text_sy = height_scale ? height_scale : 1;
}
void gfx_SetTextConfig(uint8_t config) { gx.text_clip = (config == gfx_text_clip); }
int gfx_GetTextX(void) { return gx.text_x; }
int gfx_GetTextY(void) { return gx.text_y; }
void gfx_SetTextXY(int x, int y) { gx.text_x = x; gx.text_y = y; }
uint8_t *gfx_SetFontData(const uint8_t *data) { const uint8_t *old = gx.font_data; gx.font_data = data; return (uint8_t *)old; }
void gfx_SetFontSpacing(const uint8_t *spacing) { gx.font_spacing = spacing; }
uint8_t gfx_SetFontHeight(uint8_t height) { uint8_t old = gx.text_height; gx.text_height = height; return old; }
void gfx_SetMonospaceFont(uint8_t spacing) { gx.text_mono = spacing; }

static const uint8_t *glyph(uint8_t c)
{
    static const uint8_t blank[8];
    if (gx.font_data) return gx.font_data + 8 * c;
    return c >= 32 && c < 127 ? __evo_font[c - 32] : blank;
}

uint8_t *gfx_SetCharData(uint8_t index, const uint8_t *data)
{
    if (!gx.active) gfx_Begin();
    if (!gx.own_font || gx.font_data != gx.own_font) {
        /* Fonts can be constants, so change a copy. */
        uint8_t *font = gx.own_font ? gx.own_font : malloc(8 * 256);
        if (!font) return NULL;
        for (unsigned c = 0; c < 256; c++) memcpy(font + 8 * c, glyph((uint8_t)c), 8);
        gx.font_data = gx.own_font = font;
    }
    uint8_t *character = gx.own_font + 8 * index;
    if (!data) return character;
    memcpy(character, data, 8);
    return character + 8;
}

unsigned int gfx_GetCharWidth(const char c)
{
    uint8_t code = (uint8_t)c;
    unsigned width = 8;
    if (!gx.active) gfx_Begin();
    if (gx.text_mono) width = gx.text_mono;
    else if (gx.font_spacing) width = gx.font_spacing[code];
    else if (code >= 32 && code < 127) width = __evo_font_widths[code - 32];
    return width * gx.text_sx;
}

unsigned int gfx_GetStringWidth(const char *string)
{
    unsigned width = 0;
    while (string && *string) width += gfx_GetCharWidth(*string++);
    return width;
}

static void print_text(const char *s)
{
    ensure();
    int opaque = gx.text_bg != gx.text_transp, visible = gx.text_fg != gx.text_transp;
    for (; s && *s; s++) {
        const uint8_t *data = glyph((uint8_t)*s);
        int width = (int)gfx_GetCharWidth(*s);
        for (int y = 0; y < gx.text_height * gx.text_sy; y++) {
            unsigned bits = data[y / gx.text_sy];
            if (opaque) fill_span(gx.text_x, gx.text_y + y, width, gx.text_bg, gx.text_clip);
            for (int x = 0; visible && x < 8 && x * gx.text_sx < width; x++)
                if (bits & (0x80u >> x))
                    fill_span(gx.text_x + x * gx.text_sx, gx.text_y + y, gx.text_sx, gx.text_fg, gx.text_clip);
        }
        gx.text_x += width;
    }
}

gfx_sprite_t *gfx_GetSpriteChar(char c)
{
    static uint8_t sprite[2 + 64];
    if (!gx.active) gfx_Begin();
    const uint8_t *data = glyph((uint8_t)c);
    sprite[0] = sprite[1] = 8;
    for (unsigned i = 0; i < 64; i++)
        sprite[2 + i] = data[i / 8] & (0x80u >> (i & 7)) ? gx.text_fg : gx.text_bg;
    return (gfx_sprite_t *)sprite;
}

void gfx_PrintString(const char *string) { print_text(string); }

void gfx_PrintStringXY(const char *string, int x, int y)
{
    gx.text_x = x; gx.text_y = y;
    print_text(string);
}

void gfx_PrintChar(const char c)
{
    char s[2] = { c, 0 };
    print_text(s);
}

static void print_uint(unsigned int n, uint8_t length)
{
    char buf[16];
    unsigned len = 0;
    do { buf[len++] = (char)('0' + n % 10u); n /= 10u; } while (n);
    while (len < length && len < 10u) buf[len++] = '0';
    char out[16];
    for (unsigned i = 0; i < len; i++) out[i] = buf[len - 1 - i];
    out[len] = 0;
    print_text(out);
}

void gfx_PrintUInt(unsigned int n, uint8_t length) { print_uint(n, length); }

void gfx_PrintInt(int n, uint8_t length)
{
    if (n < 0) {
        print_text("-");
        print_uint((unsigned int)(-(long)n), length);
    } else {
        print_uint((unsigned int)n, length);
    }
}

/* Everything below works on the clip region, or on the whole screen. */
typedef struct { int x0, y0, x1, y1; } area_t;

static area_t area(int clip)
{
    area_t a = { 0, 0, GFX_LCD_WIDTH, GFX_LCD_HEIGHT };
    ensure();
    if (clip) a = (area_t){ gx.xmin, gx.ymin, gx.xmax, gx.ymax };
    return a;
}

static void plot(const area_t *a, int x, int y, uint8_t c)
{
    if (x >= a->x0 && x < a->x1 && y >= a->y0 && y < a->y1) fb()[y * GFX_LCD_WIDTH + x] = c;
}

/* The widest x of an ellipse at a height of y, given one that is not too small. */
static int ellipse_width(int x, int y, long long a2, long long b2)
{
    while (x > 0 && b2 * x * (x - 1) + a2 * y * y > a2 * b2) x--;
    return x;
}

static void ellipse_impl(int cx, int cy, int a, int b, int filled, int clip)
{
    area_t r = area(clip);
    uint8_t c = gx.color;
    long long a2 = (long long)a * a, b2 = (long long)b * b;
    for (int y = 0, x = a, next; y <= b; y++, x = next) {
        next = y == b ? -1 : ellipse_width(x, y + 1, a2, b2);
        if (filled) {
            fill_span(cx - x, cy - y, 2 * x + 1, c, clip);
            if (y) fill_span(cx - x, cy + y, 2 * x + 1, c, clip);
            continue;
        }
        for (int i = next < x ? next + 1 : x; i <= x; i++) {
            plot(&r, cx - i, cy - y, c); plot(&r, cx + i, cy - y, c);
            plot(&r, cx - i, cy + y, c); plot(&r, cx + i, cy + y, c);
        }
    }
}

void gfx_Ellipse(int x, int y, uint24_t a, uint24_t b) { ellipse_impl(x, y, (int)a, (int)b, 0, 1); }
void gfx_Ellipse_NoClip(uint24_t x, uint24_t y, uint8_t a, uint8_t b) { ellipse_impl((int)x, (int)y, a, b, 0, 0); }
void gfx_FillEllipse(int x, int y, uint24_t a, uint24_t b) { ellipse_impl(x, y, (int)a, (int)b, 1, 1); }
void gfx_FillEllipse_NoClip(uint24_t x, uint24_t y, uint8_t a, uint8_t b) { ellipse_impl((int)x, (int)y, a, b, 1, 0); }

static void polygon_impl(const int *points, unsigned count, int clip)
{
    ensure();
    for (unsigned i = 0; i < count; i++) {
        const int *a = points + 2 * i, *b = points + 2 * ((i + 1) % count);
        line_impl(a[0], a[1], b[0], b[1], clip);
    }
}

void gfx_Polygon(const int *points, unsigned num_points) { polygon_impl(points, num_points, 1); }
void gfx_Polygon_NoClip(const int *points, unsigned num_points) { polygon_impl(points, num_points, 0); }

/* Fill runs of the old color, and remember one point of each run above and below.
 * Stops early if there is no memory for that. */
void gfx_FloodFill(uint24_t x, uint8_t y, uint8_t color)
{
    area_t r = area(1);
    uint8_t new = color, old;
    struct point { int16_t x, y; } *stack;
    size_t count = 0, capacity = 128;

    if ((int)x < r.x0 || (int)x >= r.x1 || y < r.y0 || y >= r.y1) return;
    old = fb()[y * GFX_LCD_WIDTH + x];
    if (old == new || !(stack = malloc(capacity * sizeof *stack))) return;
    stack[count++] = (struct point){ (int16_t)x, y };
    while (count) {
        struct point p = stack[--count];
        uint8_t *row = fb() + p.y * GFX_LCD_WIDTH;
        int from = p.x, to = p.x;
        if (row[p.x] != old) continue;
        while (from > r.x0 && row[from - 1] == old) from--;
        while (to < r.x1 && row[to] == old) row[to++] = new;
        for (int i = from; i < p.x; i++) row[i] = new;
        for (int side = -1; side <= 1; side += 2) {
            int next = p.y + side;
            if (next < r.y0 || next >= r.y1) continue;
            const uint8_t *line = fb() + next * GFX_LCD_WIDTH;
            for (int i = from; i < to; i++) {
                if (line[i] != old || (i + 1 < to && line[i + 1] == old)) continue;
                if (count == capacity) {
                    struct point *more = realloc(stack, 2 * capacity * sizeof *stack);
                    if (!more) { free(stack); return; }
                    stack = more;
                    capacity *= 2;
                }
                stack[count++] = (struct point){ (int16_t)i, (int16_t)next };
            }
        }
    }
    free(stack);
}

static void shift(int dx, int dy)
{
    area_t r = area(1);
    int width = r.x1 - r.x0 - abs(dx), height = r.y1 - r.y0 - abs(dy);
    if (width <= 0 || height <= 0) return;
    for (int i = 0; i < height; i++) {
        int y = r.y0 + (dy > 0 ? height - 1 - i : i);
        uint8_t *from = fb() + (y + (dy < 0 ? -dy : 0)) * GFX_LCD_WIDTH + r.x0 + (dx < 0 ? -dx : 0);
        uint8_t *to = fb() + (y + (dy > 0 ? dy : 0)) * GFX_LCD_WIDTH + r.x0 + (dx > 0 ? dx : 0);
        memmove(to, from, (size_t)width);
    }
}

void gfx_ShiftDown(uint8_t pixels)   { shift(0, pixels); }
void gfx_ShiftUp(uint8_t pixels)     { shift(0, -(int)pixels); }
void gfx_ShiftLeft(uint24_t pixels)  { shift(-(int)pixels, 0); }
void gfx_ShiftRight(uint24_t pixels) { shift((int)pixels, 0); }

uint16_t gfx_Darken(uint16_t color, uint8_t amount)
{
    unsigned r = (color >> 10) & 31, b = color & 31;
    unsigned g = ((color >> 5) & 31) << 1 | color >> 15;
    r = (r * amount + 128) >> 8;
    g = (g * amount + 128) >> 8;
    b = (b * amount + 128) >> 8;
    return (uint16_t)((g & 1) << 15 | r << 10 | (g >> 1) << 5 | b);
}

uint16_t gfx_Lighten(uint16_t color, uint8_t amount)
{
    return (uint16_t)~gfx_Darken((uint16_t)~color, amount);
}

gfx_sprite_t *gfx_RotateSpriteC(const gfx_sprite_t *__restrict in, gfx_sprite_t *__restrict out)
{
    unsigned w = in->width, h = in->height;
    out->width = (uint8_t)h;
    out->height = (uint8_t)w;
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) out->data[x * h + h - 1 - y] = in->data[y * w + x];
    return out;
}

gfx_sprite_t *gfx_RotateSpriteCC(const gfx_sprite_t *__restrict in, gfx_sprite_t *__restrict out)
{
    unsigned w = in->width, h = in->height;
    out->width = (uint8_t)h;
    out->height = (uint8_t)w;
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) out->data[(w - 1 - x) * h + y] = in->data[y * w + x];
    return out;
}

gfx_sprite_t *gfx_RotateSpriteHalf(const gfx_sprite_t *__restrict in, gfx_sprite_t *__restrict out)
{
    unsigned size = (unsigned)in->width * in->height;
    out->width = in->width;
    out->height = in->height;
    for (unsigned i = 0; i < size; i++) out->data[size - 1 - i] = in->data[i];
    return out;
}

gfx_sprite_t *gfx_ScaleSprite(const gfx_sprite_t *__restrict in, gfx_sprite_t *__restrict out)
{
    unsigned w = out->width, h = out->height;
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++)
            out->data[y * w + x] = in->data[y * in->height / h * in->width + x * in->width / w];
    return out;
}

/* 128 times the sine of an angle in 1/256 turns. */
static int sine(uint8_t angle)
{
    static const uint8_t quarter[65] = {
        0, 3, 6, 9, 13, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46, 49, 52, 55, 58, 60, 63,
        66, 68, 71, 74, 76, 79, 81, 84, 86, 88, 91, 93, 95, 97, 99, 101, 103, 105, 106, 108,
        110, 111, 113, 114, 116, 117, 118, 119, 121, 122, 122, 123, 124, 125, 126, 126, 127,
        127, 127, 128, 128, 128, 128
    };
    unsigned a = angle & 127;
    int value = quarter[a > 64 ? 128 - a : a];
    return angle & 128 ? -value : value;
}

/* Source position in 1/256 pixels for the output pixel (0, 0), and its steps. */
typedef struct { int size, x, y, cosine, sine; } rotation_t;

static rotation_t rotation(const gfx_sprite_t *sprite, uint8_t angle, uint8_t scale)
{
    rotation_t r = { 0 };
    int size = sprite->width, half = size * scale / 128;
    if (!scale) return r;
    r.sine = sine(angle) * 128 / scale;
    r.cosine = sine((uint8_t)(angle + 64)) * 128 / scale;
    r.size = size * scale / 64;
    if (!r.size) r.size = 1;
    if (r.size > 255) r.size = 255;
    r.x = size * 128 - half * (r.cosine + r.sine);
    r.y = size * 128 - half * (r.cosine - r.sine);
    return r;
}

/* The source pixel for (x, y), or -1 outside the sprite. */
static int rotated(const gfx_sprite_t *sprite, const rotation_t *r, int x, int y)
{
    int sx = (r->x + x * r->cosine + y * r->sine) >> 8;
    int sy = (r->y + y * r->cosine - x * r->sine) >> 8;
    int size = sprite->width;
    return sx >= 0 && sx < size && sy >= 0 && sy < size ? sprite->data[sy * size + sx] : -1;
}

gfx_sprite_t *gfx_RotateScaleSprite(const gfx_sprite_t *__restrict in, gfx_sprite_t *__restrict out,
                                    uint8_t angle, uint8_t scale)
{
    rotation_t r = rotation(in, angle, scale);
    out->width = out->height = (uint8_t)r.size;
    for (int y = 0; y < r.size; y++)
        for (int x = 0; x < r.size; x++) {
            int v = rotated(in, &r, x, y);
            out->data[y * r.size + x] = v < 0 ? gx.transparent : (uint8_t)v;
        }
    return out;
}

static uint8_t draw_rotated(const gfx_sprite_t *sprite, int x, int y, uint8_t angle, uint8_t scale,
                            int transparent, int clip)
{
    area_t a = area(clip);
    rotation_t r = rotation(sprite, angle, scale);
    for (int row = 0; row < r.size; row++)
        for (int column = 0; column < r.size; column++) {
            int v = rotated(sprite, &r, column, row);
            if (v >= 0 && v != transparent) plot(&a, x + column, y + row, (uint8_t)v);
        }
    return (uint8_t)r.size;
}

uint8_t gfx_RotatedScaledSprite(const gfx_sprite_t *s, int x, int y, uint8_t angle, uint8_t scale)
{
    return draw_rotated(s, x, y, angle, scale, -1, 1);
}
uint8_t gfx_RotatedScaledSprite_NoClip(const gfx_sprite_t *s, uint24_t x, uint8_t y, uint8_t angle, uint8_t scale)
{
    return draw_rotated(s, (int)x, y, angle, scale, -1, 0);
}
uint8_t gfx_RotatedScaledTransparentSprite(const gfx_sprite_t *s, int x, int y, uint8_t angle, uint8_t scale)
{
    return draw_rotated(s, x, y, angle, scale, gx.transparent, 1);
}
uint8_t gfx_RotatedScaledTransparentSprite_NoClip(const gfx_sprite_t *s, uint24_t x, uint8_t y,
                                                  uint8_t angle, uint8_t scale)
{
    return draw_rotated(s, (int)x, y, angle, scale, gx.transparent, 0);
}

/* A row is runs of transparent and opaque pixels in turn, each with its length,
 * until the width is reached. Only opaque runs have pixels. */
static void rlet_impl(const gfx_rletsprite_t *s, int x, int y, int clip)
{
    area_t a = area(clip);
    const uint8_t *data = s->data;
    if (x >= a.x1 || y >= a.y1 || x <= a.x0 - 256 || y <= a.y0 - 256) return;
    for (int row = y; row < y + s->height; row++) {
        for (int left = s->width, at = x; left > 0;) {
            int run = *data++;
            left -= run;
            at += run;
            if (left <= 0) break;
            run = *data++;
            left -= run;
            for (; run > 0; run--, at++, data++) plot(&a, at, row, *data);
        }
    }
}

void gfx_RLETSprite(const gfx_rletsprite_t *sprite, int x, int y) { rlet_impl(sprite, x, y, 1); }
void gfx_RLETSprite_NoClip(const gfx_rletsprite_t *sprite, uint24_t x, uint8_t y) { rlet_impl(sprite, (int)x, y, 0); }

gfx_sprite_t *gfx_ConvertFromRLETSprite(const gfx_rletsprite_t *in, gfx_sprite_t *out)
{
    const uint8_t *data = in->data;
    uint8_t *to = out->data;
    out->width = in->width;
    out->height = in->height;
    for (unsigned row = 0; row < in->height; row++)
        for (int left = in->width; left > 0;) {
            int run = *data++;
            memset(to, gx.transparent, (size_t)run);
            to += run;
            left -= run;
            if (left <= 0) break;
            run = *data++;
            memcpy(to, data, (size_t)run);
            to += run;
            data += run;
            left -= run;
        }
    return out;
}

/* Returns the size; with no output it only counts. */
static size_t make_rlet(const gfx_sprite_t *in, gfx_rletsprite_t *out)
{
    const uint8_t *from = in->data;
    size_t n = 0;
    for (unsigned row = 0; row < in->height; row++)
        for (unsigned left = in->width; left;) {
            unsigned run = 0;
            while (run < left && from[run] == gx.transparent) run++;
            if (out) out->data[n] = (uint8_t)run;
            n++;
            from += run;
            left -= run;
            if (!left) break;
            for (run = 0; run < left && from[run] != gx.transparent; run++)
                if (out) out->data[n + 1 + run] = from[run];
            if (out) out->data[n] = (uint8_t)run;
            n += 1 + run;
            from += run;
            left -= run;
        }
    if (out) {
        out->width = in->width;
        out->height = in->height;
    }
    return 2 + n;
}

gfx_rletsprite_t *gfx_ConvertToRLETSprite(const gfx_sprite_t *in, gfx_rletsprite_t *out)
{
    make_rlet(in, out);
    return out;
}

gfx_rletsprite_t *gfx_ConvertToNewRLETSprite(const gfx_sprite_t *in, void *(*malloc_routine)(size_t))
{
    gfx_rletsprite_t *out = malloc_routine(make_rlet(in, NULL));
    return out ? gfx_ConvertToRLETSprite(in, out) : NULL;
}
