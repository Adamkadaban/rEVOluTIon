#ifndef EVO_LIB_H
#define EVO_LIB_H

#include "evo_api.h"

/* RGB565 palette */
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_DARK    0x2104
#define C_GRAY    0x8410
#define C_DGRAY   0x4208
#define C_SILVER  0xC618
#define C_LGRAY   0xE71C
#define C_CREAM   0xF7BE
#define C_NAVY    0x0009
#define C_BLUE    0x035E
#define C_SKY     0x5DC9
#define C_ICE     0xE73F
#define C_RED     0xF800
#define C_DRED    0x8000
#define C_GREEN   0x07E0
#define C_DGREEN  0x03E0
#define C_FOREST  0x0220
#define C_YELLOW  0xFFE0
#define C_ORANGE  0xFD20
#define C_CYAN    0x07FF
#define C_PURPLE  0x8010
#define C_PINK    0xF81F
#define C_BROWN   0x8200

/* Convert 8-bit RGB to the Evo's RGB565 pixel format. */
static inline u16 evo_rgb(u8 r, u8 g, u8 b) {
    return (u16)(((u16)(r >> 3) << 11) | ((u16)(g >> 2) << 5) | (u16)(b >> 3));
}

/* Coarse busy-loop delays (~25 ms / ~8 ms); prefer delay_ms(). */
#define FRAME_DELAY 1200000u
#define FAST_DELAY   400000u

static inline int evo_strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

/* Present a row band on v4+ runtimes, falling back to full present(). */
static inline void evo_present_rows(AppAPI *api, u32 first, u32 rows) {
    if (first >= 240u || !rows || rows > 240u - first) return;
    if (api->api_version >= 4u && api->present_rows)
        api->present_rows(first, rows);
    else
        api->present();
}

/* Raw scancode held state on v5+; returns 0 on older runtimes. */
static inline int evo_key_down(AppAPI *api, u16 key) {
    return api->api_version >= 5u && api->key_down ? api->key_down(key) : 0;
}

/* Direct-framebuffer helpers (faster than per-rect API calls). */
static inline void fb_pixel(AppAPI *api, int x, int y, u16 c) {
    if ((unsigned)x < 320u && (unsigned)y < 240u)
        api->fb[y * 320 + x] = c;
}

/* Draw 8-bit pixels through a palette of 256 RGB565 colors. The rectangle must be
 * on the screen. Fastest with x, w, src and stride in multiples of 4. */
static inline void fb_blit8(AppAPI *api, int x, int y, int w, int h,
                            const u8 *src, int stride, const u16 *palette) {
    typedef u32 __attribute__((may_alias)) word;
    volatile u16 *out = api->fb + y * 320 + x;
    int fast = !(((u32)(unsigned long)out | (u32)(unsigned long)src | (u32)stride) & 3);
    for (; h > 0; h--, out += 320, src += stride) {
        int i = 0;
        for (; fast && i + 4 <= w; i += 4) {
            u32 p = *(const word *)(src + i);
            volatile word *o = (volatile word *)(out + i);
            o[0] = palette[p & 255] | (u32)palette[p >> 8 & 255] << 16;
            o[1] = palette[p >> 16 & 255] | (u32)palette[p >> 24] << 16;
        }
        for (; i < w; i++) out[i] = palette[src[i]];
    }
}

static inline void fb_fill(AppAPI *api, int x, int y, int w, int h, u16 c) {
    if (w <= 0 || h <= 0 || x >= 320 || y >= 240) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w > 320 - x) w = 320 - x;
    if (h > 240 - y) h = 240 - y;
    if (w <= 0 || h <= 0) return;
    for (int yy = y; yy < y + h; yy++) {
        volatile u16 *row = api->fb + yy * 320 + x;
        for (int xx = 0; xx < w; xx++) row[xx] = c;
    }
}

static inline void fb_frame(AppAPI *api, int x, int y, int w, int h, u16 c) {
    if (w <= 0 || h <= 0 || x >= 320 || y >= 240) return;
    fb_fill(api, x, y, w, 1, c);
    if ((long long)y + h <= 240) fb_fill(api, x, y + (h - 1), w, 1, c);
    fb_fill(api, x, y, 1, h, c);
    if ((long long)x + w <= 320) fb_fill(api, x + (w - 1), y, 1, h, c);
}

static inline void draw_frame_box(AppAPI *api, int x, int y, int w, int h, u16 bg, u16 border) {
    api->fill_rect(x, y, w, h, bg);
    fb_frame(api, x, y, w, h, border);
}

static inline void draw_shadow(AppAPI *api, int x, int y, int w, int h, u16 c) {
    if (x >= 320 || y >= 240) return;
    fb_fill(api, x + 2, y + 2, w, h, c);
}

/* Integer to decimal string. buf must have room for 12 chars. */
static inline const char *evo_itoa(s32 v, char *buf) {
    char tmp[12];
    int n = 0, p = 0;
    u32 uv;
    if (v < 0) { uv = (u32)(-(v + 1)) + 1u; buf[p++] = '-'; }
    else uv = (u32)v;
    if (uv == 0) tmp[n++] = '0';
    while (uv) { tmp[n++] = (char)('0' + (uv % 10u)); uv /= 10u; }
    while (n > 0) buf[p++] = tmp[--n];
    buf[p] = 0;
    return buf;
}

static inline void draw_int(AppAPI *api, int x, int y, s32 v, u16 c, int scale) {
    char buf[12];
    api->draw_text(x, y, evo_itoa(v, buf), c, scale);
}

static inline void draw_int_center(AppAPI *api, int cx, int y, s32 v, u16 c, int scale) {
    char buf[12];
    const char *s = evo_itoa(v, buf);
    api->draw_text_center(cx, y, s, c, scale);
}

/* Draw an integer as fixed-point with 2 decimals (value is in hundredths). */
static inline void draw_fixed2(AppAPI *api, int x, int y, s32 hundredths, u16 c, int scale) {
    char buf[16];
    int p = 0;
    u32 uv;
    char tmp[12];
    int n = 0;
    if (hundredths < 0) { uv = (u32)(-(hundredths + 1)) + 1u; buf[p++] = '-'; }
    else uv = (u32)hundredths;
    u32 whole = uv / 100u;
    u32 frac = uv % 100u;
    if (whole == 0) tmp[n++] = '0';
    while (whole) { tmp[n++] = (char)('0' + (whole % 10u)); whole /= 10u; }
    while (n) buf[p++] = tmp[--n];
    buf[p++] = '.';
    buf[p++] = (char)('0' + (frac / 10u));
    buf[p++] = (char)('0' + (frac % 10u));
    buf[p] = 0;
    api->draw_text(x, y, buf, c, scale);
}

static inline void draw_fixed2_center(AppAPI *api, int cx, int y, s32 hundredths, u16 c, int scale) {
    char buf[16];
    int p = 0;
    u32 uv;
    char tmp[12];
    int n = 0;
    if (hundredths < 0) { uv = (u32)(-(hundredths + 1)) + 1u; buf[p++] = '-'; }
    else uv = (u32)hundredths;
    u32 whole = uv / 100u;
    u32 frac = uv % 100u;
    if (whole == 0) tmp[n++] = '0';
    while (whole) { tmp[n++] = (char)('0' + (whole % 10u)); whole /= 10u; }
    while (n) buf[p++] = tmp[--n];
    buf[p++] = '.';
    buf[p++] = (char)('0' + (frac / 10u));
    buf[p++] = (char)('0' + (frac % 10u));
    buf[p] = 0;
    api->draw_text_center(cx, y, buf, c, scale);
}

static inline s32 isqrt32(u32 n) {
    u32 res = 0, bit = 1u << 30;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= res + bit) { n -= res + bit; res = (res >> 1) + bit; }
        else res >>= 1;
        bit >>= 2;
    }
    return (s32)res;
}

/* Header/footer helpers shared by classic apps. */
static inline void draw_app_header(AppAPI *api, const char *title, u16 bg) {
    fb_fill(api, 0, 0, 320, 22, bg);
    fb_fill(api, 0, 22, 320, 1, C_DARK);
    api->draw_text(8, 4, title, C_WHITE, 2);
}

static inline void draw_app_footer(AppAPI *api, const char *hint) {
    fb_fill(api, 0, 222, 320, 18, C_CREAM);
    fb_fill(api, 0, 222, 320, 1, C_DARK);
    api->draw_text(6, 228, hint, C_DARK, 1);
}

/* 8x8 1bpp icon helper: draw bitmap in a color with an optional 1px shadow. */
static inline void draw_icon_shadow(AppAPI *api, int x, int y, const u8 *bmp, u16 fg, u16 sh, int scale) {
    if (x >= 320 || y >= 240) return;
    api->draw_icon(x + 1, y + 1, bmp, sh, scale);
    api->draw_icon(x, y, bmp, fg, scale);
}

#endif
