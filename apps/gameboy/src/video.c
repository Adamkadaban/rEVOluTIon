/* Scales the picture to the calculator's 320x240 display.
 *
 * Fit is 240x216, 1.5 times the size: two pixels become three, with a blend of
 * both in the middle. Fill is the whole display. Lines that did not change since
 * the last frame are skipped. */
#pragma GCC optimize ("O2")
#include <string.h>

#include "app.h"

uint8_t screen_mode;
uint8_t picture[GB_H][GB_W] __attribute__((aligned(4)));
static uint32_t versions[GB_H];
static uint8_t drawn[GB_H];

#define ROW(y) ((uint16_t *)(uintptr_t)api->fb + (y) * 320)
#define BLEND(a, b) (((a) & (b)) + ((((a) ^ (b)) & 0xF7DE) >> 1))
#define BLEND2(a, b) (((a) & (b)) + ((((a) ^ (b)) & 0xF7DEF7DEu) >> 1))

static void blend_rows(uint16_t *out, const uint16_t *a, const uint16_t *b, unsigned pixels)
{
    uint32_t *to = (uint32_t *)out;
    const uint32_t *p = (const uint32_t *)a, *q = (const uint32_t *)b;
    for (unsigned i = pixels / 2; i; i--) {
        uint32_t v = *p++, w = *q++;
        *to++ = BLEND2(v, w);
    }
}

static void row_fit(uint16_t *out, const uint8_t *in, const uint16_t *colors)
{
    uint32_t *to = (uint32_t *)out;
    for (unsigned i = GB_W / 4; i; i--, in += 4) {
        uint32_t a = colors[in[0]], b = colors[in[1]], c = colors[in[2]], d = colors[in[3]];
        *to++ = a | BLEND(a, b) << 16;
        *to++ = b | c << 16;
        *to++ = BLEND(c, d) | d << 16;
    }
}

static void row_fill(uint16_t *out, const uint8_t *in, const uint16_t *colors)
{
    uint32_t *to = (uint32_t *)out;
    for (unsigned i = GB_W; i; i--) *to++ = colors[*in++] * 0x10001u;
}

static void row_small(uint16_t *out, const uint8_t *in, const uint16_t *colors)
{
    uint32_t *to = (uint32_t *)out;
    for (unsigned i = GB_W / 2; i; i--, in += 2) *to++ = colors[in[0]] | (uint32_t)colors[in[1]] << 16;
}

static void show_line(unsigned y, const uint16_t *colors)
{
    const uint8_t *in = picture[y];
    if (screen_mode == SCREEN_SMALL) {
        row_small(ROW(48 + y) + 80, in, colors);
    } else if (screen_mode == SCREEN_FILL) {
        /* Three lines become five rows. */
        unsigned third = y % 3, at = y / 3 * 5 + (third == 1 ? 2 : third * 2);
        uint16_t *row = ROW(at);
        row_fill(row, in, colors);
        if (third) blend_rows(ROW(at - 1), ROW(at - 2), row, 320);
        if (third < 2 && drawn[y + 1]) blend_rows(ROW(at + 1), row, ROW(at + 2), 320);
    } else {
        uint16_t *row = ROW(12 + y / 2 * 3) + 40;
        if (!(y & 1)) {
            row_fit(row, in, colors);
            if (drawn[y + 1]) blend_rows(row + 320, row, row + 640, 240);
        } else {
            row_fit(row + 640, in, colors);
            blend_rows(row + 320, row, row + 640, 240);
        }
    }
}

void video_line(Gb *g, unsigned y, const uint8_t *pixels)
{
    if (drawn[y] && versions[y] == g->colors_version && !memcmp(picture[y], pixels, GB_W)) return;
    memcpy(picture[y], pixels, GB_W);
    versions[y] = g->colors_version;
    show_line(y, g->colors);
    drawn[y] = 1;
}

void video_repaint(void)
{
    for (unsigned y = 0; y < GB_H; y++) {
        versions[y] = gb.colors_version;
        show_line(y, gb.colors);
        drawn[y] = 1;
    }
}

void video_reset(void)
{
    api->clear(0);
    memset(drawn, 0, sizeof drawn);
}

void video_blank(void)
{
    static const uint8_t white[GB_W] __attribute__((aligned(4))) = {
        [0 ... GB_W - 1] = GB_WHITE };
    for (unsigned y = 0; y < GB_H; y++) video_line(&gb, y, white);
}

void video_preview(int x, int y)
{
    for (unsigned i = 0; i < GB_H; i++) row_small(ROW(y + i) + x, picture[i], gb.colors);
}
