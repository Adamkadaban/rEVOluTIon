/* RGB565 implementation of the common GraphX API subset. */
#include <graphx.h>
#include <evo_runtime.h>
#include <string.h>
#include <stdlib.h>

uint16_t gfx_palette[256];

static struct {
    AppAPI *api;
    uint8_t active;
    uint8_t color, transparent;
    int xmin, ymin, xmax, ymax;
    uint8_t draw;
    uint8_t text_fg, text_bg, text_transp;
    uint8_t text_sx, text_sy, text_clip, text_mono, text_height;
    int text_x, text_y;
    const uint8_t *font_data, *font_spacing;
} gx;

static inline uint16_t rgb565(uint8_t idx)
{
    uint16_t p = gfx_palette[idx];
    return (uint16_t)(((p & 0x7FE0u) << 1) | ((p >> 15) << 5) | (p & 0x001Fu));
}

static inline uint16_t *fb(void)
{
    return (uint16_t *)gx.api->fb;
}

static void ensure(void)
{
    if (!gx.active) gfx_Begin();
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
    gx.color = 0;
    gx.transparent = 0;
    gx.xmin = 0; gx.ymin = 0; gx.xmax = GFX_LCD_WIDTH; gx.ymax = GFX_LCD_HEIGHT;
    gx.draw = gfx_screen;
    gx.text_fg = 0; gx.text_bg = 255; gx.text_transp = 255;
    gx.text_sx = 1; gx.text_sy = 1; gx.text_clip = 0;
    gx.text_x = 0; gx.text_y = 0;
    gx.font_data = NULL; gx.font_spacing = NULL;
    gx.text_mono = 0; gx.text_height = 8;
    default_palette();
}

void gfx_End(void)
{
    gx.active = 0;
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

static void fill_span(int x, int y, int w, uint16_t c, int use_clip)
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
    uint16_t *p = fb();
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = p + yy * GFX_LCD_WIDTH;
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    }
}

void gfx_FillScreen(uint8_t index)
{
    ensure();
    uint16_t c = rgb565(index);
    uint16_t *p = fb();
    for (int i = 0; i < GFX_LCD_WIDTH * GFX_LCD_HEIGHT; i++) p[i] = c;
}

void gfx_ZeroScreen(void)
{
    ensure();
    uint16_t *p = fb();
    for (int i = 0; i < GFX_LCD_WIDTH * GFX_LCD_HEIGHT; i++) p[i] = rgb565(0);
}

void gfx_SetPixel(uint24_t x, uint8_t y)
{
    ensure();
    if (x >= GFX_LCD_WIDTH || y >= GFX_LCD_HEIGHT) return;
    fb()[y * GFX_LCD_WIDTH + x] = rgb565(gx.color);
}

uint8_t gfx_GetPixel(uint24_t x, uint8_t y)
{
    ensure();
    if (x >= GFX_LCD_WIDTH || y >= GFX_LCD_HEIGHT) return 0;
    uint16_t c = fb()[y * GFX_LCD_WIDTH + x];
    for (unsigned i = 0; i < 256; i++) if (rgb565((uint8_t)i) == c) return (uint8_t)i;
    return 0;
}

void gfx_FillRectangle(int x, int y, int w, int h)
{
    ensure();
    fill_span(x, y, w, rgb565(gx.color), 1);
    for (int yy = y + 1; yy < y + h; yy++) fill_span(x, yy, w, rgb565(gx.color), 1);
}

void gfx_FillRectangle_NoClip(uint24_t x, uint8_t y, uint24_t w, uint8_t h)
{
    ensure();
    uint16_t c = rgb565(gx.color);
    for (int yy = 0; yy < (int)h; yy++) fill_span((int)x, (int)y + yy, (int)w, c, 0);
}

void gfx_HorizLine(int x, int y, int len)
{
    ensure();
    fill_span(x, y, len, rgb565(gx.color), 1);
}

void gfx_HorizLine_NoClip(uint24_t x, uint8_t y, uint24_t len)
{
    ensure();
    fill_span((int)x, (int)y, (int)len, rgb565(gx.color), 0);
}

void gfx_VertLine(int x, int y, int len)
{
    ensure();
    uint16_t c = rgb565(gx.color);
    for (int yy = y; yy < y + len; yy++) fill_span(x, yy, 1, c, 1);
}

void gfx_VertLine_NoClip(uint24_t x, uint8_t y, uint24_t len)
{
    ensure();
    uint16_t c = rgb565(gx.color);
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
    uint16_t c = rgb565(gx.color);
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
    uint16_t c = rgb565(gx.color);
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
    uint16_t c = rgb565(gx.color);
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

void gfx_SetDraw(uint8_t location) { gx.draw = location; }
uint8_t gfx_GetDraw(void) { return gx.draw; }
void gfx_Wait(void) { }
void gfx_SwapDraw(void) { ensure(); gx.api->present(); }
void gfx_Blit(gfx_location_t src) { ensure(); if (src == gfx_buffer) gx.api->present(); }
void gfx_BlitLines(gfx_location_t src, uint8_t y_loc, uint8_t num_lines)
{
    ensure();
    if (src == gfx_buffer && gx.api->api_version >= 4u && gx.api->present_rows)
        gx.api->present_rows(y_loc, num_lines);
    else if (src == gfx_buffer) gx.api->present();
}
void gfx_BlitRectangle(gfx_location_t src, uint24_t x, uint8_t y,
                       uint24_t width, uint8_t height)
{
    (void)x; (void)width;
    gfx_BlitLines(src, y, height);
}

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
    uint16_t *dst = fb();
    for (int yy = y0; yy < y1; yy++) {
        const uint8_t *src = s->data + (yy - y) * w + (x0 - x);
        uint16_t *row = dst + yy * GFX_LCD_WIDTH;
        for (int xx = x0; xx < x1; xx++, src++) {
            uint8_t v = *src;
            if (transparent >= 0 && v == (uint8_t)transparent) continue;
            row[xx] = rgb565(v);
        }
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
                        fb()[py * GFX_LCD_WIDTH + px] = rgb565(v);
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
                        fb()[py * GFX_LCD_WIDTH + px] = rgb565(v);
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
uint8_t *gfx_SetCharData(uint8_t index, const uint8_t *data) { (void)index; (void)data; return NULL; }
void gfx_SetFontSpacing(const uint8_t *spacing) { gx.font_spacing = spacing; }
uint8_t gfx_SetFontHeight(uint8_t height) { uint8_t old = gx.text_height; gx.text_height = height; return old; }
void gfx_SetMonospaceFont(uint8_t spacing) { gx.text_mono = spacing; }

unsigned int gfx_GetStringWidth(const char *string)
{
    ensure();
    if (!string) return 0;
    int scale = gx.text_sx;
    return gx.api->text_width ? gx.api->text_width(string, scale) : (unsigned int)(strlen(string) * 8 * scale);
}

unsigned int gfx_GetCharWidth(const char c)
{
    char s[2] = { c, 0 };
    return gfx_GetStringWidth(s);
}

static void print_text(const char *s)
{
    ensure();
    if (!s) return;
    int scale = (gx.text_sx + gx.text_sy) / 2;
    if (scale < 1) scale = 1;
    if (gx.text_bg != gx.text_transp) {
        unsigned w = gfx_GetStringWidth(s);
        fill_span(gx.text_x, gx.text_y, (int)w, rgb565(gx.text_bg), gx.text_clip);
    }
    if (gx.api->draw_text)
        gx.api->draw_text(gx.text_x, gx.text_y, s, rgb565(gx.text_fg), scale);
    gx.text_x += (int)gfx_GetStringWidth(s);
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
