/* Mandelbrot and Julia explorer */
#include "evo_api.h"
#include "evo_lib.h"

enum { W = 320, H = 230, Q = 26, ONE = 1 << Q, HOME_STEP = ONE / 80,
       PLUS = 10, MINUS, TIMES, DIVIDE, LN = 43, LOG = 44,
       BOX_X = 30, BOX_Y = 34, BOX_W = 260, BOX_H = 162, KEY_X = 40, DESC_X = 102 };
typedef struct { int x, y, step; } View;
typedef struct {
    View mandel, julia;
    int in_julia, show_c, iterations, block;
} Graph;

static const u16 kPalette[64] = {
    0xF924, 0xF9C4, 0xFA64, 0xFB04, 0xFBA4, 0xFC44, 0xFD04, 0xFDA4,
    0xFE44, 0xFEE4, 0xFF84, 0xFFE4, 0xE7E4, 0xCFE4, 0xBFE4, 0xA7E4,
    0x97E4, 0x7FE4, 0x6FE4, 0x57E4, 0x47E4, 0x2FE4, 0x27E6, 0x27E9,
    0x27EB, 0x27EE, 0x27F0, 0x27F3, 0x27F5, 0x27F8, 0x27FA, 0x27FD,
    0x27FF, 0x275F, 0x26BF, 0x261F, 0x257F, 0x24DF, 0x243F, 0x239F,
    0x22FF, 0x225F, 0x219F, 0x293F, 0x413F, 0x513F, 0x693F, 0x793F,
    0x913F, 0xA13F, 0xB93F, 0xC93F, 0xE13F, 0xF93F, 0xF93E, 0xF93B,
    0xF939, 0xF936, 0xF934, 0xF931, 0xF92E, 0xF92C, 0xF929, 0xF927,
};

/* Return the escape iteration count, or 0 for points inside the set. */
static int escape(int x, int y, int cx, int cy, int julia, int limit) {
    if (julia) {
        if (x >= 3*ONE || x <= -3*ONE || y >= 3*ONE || y <= -3*ONE)
            return 1;
        int next = (int)(((long long)x*x - (long long)y*y) >> Q) + cx;
        y = (int)(((long long)x*y) >> (Q-1)) + cy;
        x = next;
    } else {
        cx = x; cy = y;
    }
    int n = 1;
    for (; n <= limit; n++) {
        if (x > 2*ONE || x < -2*ONE || y > 2*ONE || y < -2*ONE)
            break;
        long long xx = (long long)x*x, yy = (long long)y*y;
        if (xx + yy > 4LL*ONE*ONE) break;
        int next = (int)((xx - yy) >> Q) + cx;
        int next_y = (int)(((long long)x*y) >> (Q-1)) + cy;
        if (x == next && y == next_y) return 0;
        y = next_y;
        x = next;
    }
    return n > limit ? 0 : n;
}

static u16 fractal_color(int n) {
    if (!n) return C_BLACK;
    return kPalette[n & 63];
}

static char *append(char *p, const char *s) {
    while (*s) *p++ = *s++;
    return p;
}

static char *number(char *p, unsigned n) {
    char digits[10];
    int i = 0;
    do { digits[i++] = '0' + n%10; n /= 10; } while (n);
    while (i) *p++ = digits[--i];
    return p;
}

/* Four decimal places, rounded to nearest (half of 0.0001 added). */
static char *coord(char *p, int value) {
    if (value < 0) { *p++ = '-'; value = -value; }
    value += ONE / 20000;
    *p++ = '0' + (value >> Q);
    *p++ = '.';
    unsigned frac = (unsigned)value & (ONE-1);
    for (int i = 0; i < 4; i++) {
        frac *= 10;
        *p++ = '0' + (frac >> Q);
        frac &= ONE-1;
    }
    return p;
}

/* Zoom relative to the home view: x1 at launch, doubling per zoom in. */
static char *zoom(char *p, int step) {
    *p++ = 'x';
    if (step > HOME_STEP) return append(p, "1/2");
    int level = 0;
    for (int s = HOME_STEP; s > step; s >>= 1) level++;
    if (level < 10) return number(p, 1u << level);
    return number(append(p, "2^"), (unsigned)level);
}

static void status(AppAPI *api, const Graph *g) {
    int param = g->in_julia && g->show_c;
    const View *v = (!g->in_julia || param) ? &g->mandel : &g->julia;
    const View *shown = g->in_julia ? &g->julia : &g->mandel;
    char line[40], *p = line;
    p = coord(append(p, param ? "jX" : "X"), v->x);
    p = coord(append(p, param ? " jY" : " Y"), v->y);
    if (!param) {
        int n = g->in_julia ? 100 : g->iterations;
        p = number(append(p, " I"), (unsigned)n);
    }
    p = zoom(append(p, " "), shown->step);
    *p = 0;
    fb_fill(api, 0, H, W, 1, C_WHITE);
    fb_fill(api, 0, H+1, W, 9, C_BLACK);
    api->draw_text(3, 232, line, C_WHITE, 1);
    api->draw_text(208, 232, "F1 HELP", C_YELLOW, 1);
    api->draw_text(266, 232, g->in_julia ? (g->show_c ? "JULIA C" : "JULIA") : "MANDEL",
                   C_WHITE, 1);
}

/* '\t' separates key and description; '\n' ends each row. */
static const char kHelp[] =
    "F1\tSHOW OR HIDE HELP\n"
    "F2 OR +\tZOOM IN\n"
    "F3 OR -\tZOOM OUT\n"
    "ARROWS\tPAN VIEW\n"
    "* AND /\tMORE / FEWER ITERS\n"
    "LN\tMANDEL OR JULIA MODE\n"
    "LOG\tSHOW JULIA SEED\n"
    "0 TO 9\tBLOCK SIZE, 1 IS SHARP\n"
    "ENTER\tREDRAW WITH NEW ITERS\n"
    "DEL\tSTOP DRAWING EARLY\n"
    "CLEAR\tEXIT\n"
    "\tPRESS ANY KEY TO CLOSE\n";

static void help(AppAPI *api) {
    draw_frame_box(api, BOX_X, BOX_Y, BOX_W, BOX_H, C_BLACK, C_WHITE);
    api->draw_text_center(W/2, BOX_Y+6, "FRACTALS CONTROLS", C_YELLOW, 1);
    const char *s = kHelp;
    char cell[28];
    int y = BOX_Y+20, x = KEY_X;
    while (*s) {
        int n = 0;
        while (*s != '\t' && *s != '\n' && n < (int)sizeof cell - 1) cell[n++] = *s++;
        cell[n] = 0;
        if (n) api->draw_text(x, y, cell, x == KEY_X ? C_YELLOW : C_WHITE, 1);
        if (*s == '\t') x = DESC_X;
        else if (*s == '\n') { x = KEY_X; y += 11; }
        if (*s) s++;
    }
}

/* Draw rows [top, bottom). Del keeps the partial frame; Clear aborts. */
static int render(AppAPI *api, const Graph *g, int top, int bottom) {
    const View *v = g->in_julia ? &g->julia : &g->mandel;
    int size = g->block, deferred = 0;
    top -= top % size;
    fb_fill(api, 0, top, W, bottom-top, C_BLACK);
    for (int py = top; py < bottom; py += size) {
        int key = api->poll_key();
        if (key == K_CLEAR) return K_CLEAR;
        if (key == K_DEL) return 0;
        if (!deferred) deferred = key;
        int iy = v->y + (py-H/2)*v->step;
        int h = H-py < size ? H-py : size;
        volatile u16 *row = api->fb + W*py;
        for (int px = 0; px < W; px += size) {
            u16 color = fractal_color(escape(v->x + (px-W/2)*v->step, iy,
                                             g->mandel.x, g->mandel.y, g->in_julia,
                                             g->in_julia ? 100 : g->iterations));
            int w = W-px < size ? W-px : size;
            for (int i = 0; i < w; i++) row[px+i] = color;
        }
        for (int dy = 1; dy < h; dy++)
            for (int x = 0; x < W; x++) row[dy*W+x] = row[x];
    }
    return deferred;
}

static int pan(int p, int delta) {
    p += delta;
    return p < -4*ONE ? -4*ONE : p > 4*ONE ? 4*ONE : p;
}

EVO_ENTRY {
    Graph g;
    g.mandel.x = -(int)(39LL*ONE/80);
    g.mandel.y = 0;
    g.mandel.step = HOME_STEP;
    g.in_julia = g.show_c = 0;
    g.iterations = 100;
    g.block = 1;
    /* redraw: full frame; restore: only rows under the help box;
     * refresh: status bar only. The help box is open at launch. */
    int redraw = 1, restore = 0, refresh = 0, show_help = 1;
    for (;;) {
        int key = 0;
        if (redraw || restore) {
            key = redraw ? render(api, &g, 0, H)
                         : render(api, &g, BOX_Y, BOX_Y+BOX_H);
            if (key == K_CLEAR) return 0;
        }
        if (show_help) help(api);
        if (redraw || restore || refresh) { status(api, &g); api->present(); }
        redraw = restore = refresh = 0;
        if (!key) key = api->wait_key();
        if (key == K_CLEAR) return 0;
        if (show_help) {
            /* Any key closes help; the key is not otherwise acted on. */
            show_help = 0;
            restore = 1;
            continue;
        }
        View *v = g.in_julia ? &g.julia : &g.mandel;
        int d = 10*v->step;
        switch (key) {
        case K_LEFT:  v->x = pan(v->x, -d); break;
        case K_RIGHT: v->x = pan(v->x, d); break;
        case K_UP:    v->y = pan(v->y, -d); break;
        case K_DOWN:  v->y = pan(v->y, d); break;
        case K_F2: case PLUS:
            if (v->step <= 1) continue;
            v->step >>= 1;
            break;
        case K_F3: case MINUS:
            if (v->step > ONE/64) continue;
            v->step <<= 1;
            break;
        case LN:
            g.in_julia = !g.in_julia;
            if (g.in_julia) {
                g.julia.x = g.julia.y = 0;
                g.julia.step = HOME_STEP;
            }
            break;
        case K_ENTER: break;
        case LOG:
            if (g.in_julia) { g.show_c = !g.show_c; refresh = 1; }
            continue;
        case TIMES: case DIVIDE:
            if (!g.in_julia) {
                if (key == TIMES && g.iterations < 250) g.iterations += 10;
                else if (key == DIVIDE && g.iterations > 10) g.iterations -= 10;
                else continue;
                refresh = 1;  /* applied on the next redraw (Enter) */
            }
            continue;
        case K_2ND: case K_ALPHA:
            continue;
        default: {
            static const u8 digit[10] = {K_D0,K_D1,K_D2,K_D3,K_D4,
                                         K_D5,K_D6,K_D7,K_D8,K_D9};
            int i = 0;
            while (i < 10 && key != digit[i]) i++;
            if (i == 10) {
                /* F1 or any unassigned key opens the help box. */
                show_help = 1;
                refresh = 1;
                continue;
            }
            int size = i ? i : 10;
            if (size == g.block) continue;
            g.block = size;
            break;
        }
        }
        g.show_c = 0;
        redraw = 1;
    }
}
